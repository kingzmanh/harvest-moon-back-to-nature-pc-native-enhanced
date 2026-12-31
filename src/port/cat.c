/* A cat lives on the farm. It is drawn the way the game draws its dog: a small picture that faces the
 * camera, one dot of it as large as a dot of the console's picture, four slanting directions, six
 * pictures a walk (tools/catsprite.py makes them); or, if somebody likes that better, in the round
 * (critters.c). She goes where she likes, stands, looks about and goes on.
 *
 * She is shy: at first she runs from the player. By the door of his house stands her bowl. What he puts
 * into it she eats as soon as he is away from it. After three days with food she lets him stroke her,
 * after three days with stroking she lets him lift her; then the game carries her as it carries the
 * dog: it has always had a cat among its things (108 hexadecimal), only never one to be picked up. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include "tracks.h"
#include "recomp_rt.h"
#include "amount.h"
#include "cat.h"
#include "guard.h"
#include "cat_sprite.h"
#include "flats.h"
#include "items.h"
#include "sun.h"
#include "wings.h"
#include "snow.h"
#include "gulls.h"
#include "critters.h"
#include "nature.h"
#include "weeds.h"
#include "crops.h"
#include "wild.h"

int port_cat = 1, port_catcoat = 0, port_catshape = 0, port_catplays = 1, port_cathouse = 1, port_catbasket = 1, port_catinner = 1, port_catdog = 1;
#define HERO 0x80071B00u
#define SEASON 0x80070CF2u
#define PLAYER 0x80071A00u
#define FACING (PLAYER + 56)
#define MODE   (PLAYER + 60)
#define FLAGS  (PLAYER + 108)
#define INHAND (PLAYER + 138)
#define CUE    (PLAYER + 716)
#define F_SCENE (1u << 10)
#define F_SHOWS (1u << 14 | 1u << 15)
#define F_BIG   (1u << 27)
#define F_ITEM  (1u << 28)
#define CROSS 0x40
#define CATTHING 0x108
#define HIS_CUE 0x8000C100u     /* what the other player feels (coop.c) */
#define PI 3.14159265f
#define DT (1 / 60.0f)
#define SPEED 170.0f            /* the dog has 360 */
#define STRIDE 82.0f            /* so far it comes in the six pictures of a walk */
#define MOST 4
#define OUTX -4470.0f          /* between the door and the letter box; the door is there on all farms */
#define OUTZ 3610.0f
static float dish_[2] = { OUTX, OUTZ };      /* the bowl of where he is: by the door, or in the house */
#define BOWLX dish_[0]
#define BOWLZ dish_[1]
enum { STANDS, WALKS, SITS, EATS, STROKED, WASHES, STRETCHES, PLAYS, SLEEPS, GOES_OUT, COMES_IN };
enum { SNEAKS, WIGGLES, LEAPS, HAS_IT, STRIKES, CHASES, GOES };       /* how she plays */
typedef struct { float shown, nap, p[3], act, beat, look, hurry, face, run, still, fun, from[2], to[2], up, high; int dir, state, pic, coat, comes, dash, game, prey, tries; } cat_t;      /* shown: 1, or less while she goes through the door; nap: she is petted while she sleeps; dash: she runs from him, a little faster than he can; fun: how long till she feels like playing; up: so far off the ground; prey: which butterfly, -1 something in the grass */
static cat_t cat[MOST]; static int ncat; static float hero[3], hero_moves, me_[3], me_moves; static view_t eye;       /* hero: whom she minds now, the nearer one of two players; me_: the one who plays here */
static struct { float p[2], v[2]; } other[24]; static int nother;       /* the dog and the other animals: where they are, how they move */
static const float WAY[4][2] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };
static u32 seed = 0x3C6EF35F;
static float rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (seed >> 8) / 16777216.0f; }
static float among(float a, float b) { return a + (b - a) * rnd(); }
static int inside;              /* he is in his house and she may be there too */
static float bed_[2]; static int has_bed, has_dish = 1;
static float to_bed(float x, float z) { return has_bed ? hypotf(x - bed_[0], z - bed_[1]) : 1e9f; }
static float ground(float x, float z) { return inside ? -27 * fminf(1, fmaxf(0, (138 - to_bed(x, z)) / 26)) : wings_top(x, z) - (snow_ready() ? snow_top(x, z) : 0); }

/* ------------------------------------------------------------ how well they know each other; kept with each save */
#define DAYS 3
static struct { int fed, strokes, fed_on, stroked_on, food, inner, basket; } tie;       /* the days count from 1, 0 is never; food: what lies in the bowl, inner: in the one in the house; basket: he has bought her a bed */
static int held, by_door;       /* he carries her; she waits by the bowl */
static int at_home;             /* she is in his house */
static int today(void) { return RD16(SEASON - 2) * 120 + (RD16(SEASON) & 3) * 30 + RD16(SEASON + 2) + 1; }
static int trust(void) { return tie.fed < DAYS ? 0 : tie.strokes < DAYS ? 1 : 2; }
static void say(const char *what) { rt_log("cat: %s: fed on %d days, stroked on %d, food %x%s%x%s\n", what, tie.fed, tie.strokes, tie.food, tie.inner ? " and inside " : "/", tie.inner, tie.basket ? ", a basket" : ""); }
#define FOOD (*(inside ? &tie.inner : &tie.food))
static void eaten(int *what) { if (!*what) return; *what = 0; if (tie.fed_on != today()) { tie.fed_on = today(); tie.fed++; } say("she has eaten"); }

#define KEPT 24
#define FILE_ "memcards/cat.dat"
typedef struct { u32 mark; s16 v[6]; } kept_t;
static struct { int on; kept_t k; } waits; static u8 *test_save; static u32 test_len;       /* tests: HMBTN_CATKEEP=blank, then as if he had saved */
static u32 mark_of(const u8 *d, u32 n) { u32 h = 2166136261u; while (n--) h = (h ^ *d++) * 16777619u; return h; }
static int all_kept(kept_t *k) { char head[4]; int n = 0; FILE *f = fopen(FILE_, "rb"); if (!f) return 0; if (fread(head, 1, 4, f) == 4 && !memcmp(head, "CAT1", 4)) n = (int)fread(k, sizeof *k, KEPT, f); fclose(f); return n; }
void cat_saved(const u8 *data, u32 len) {
    kept_t k[KEPT + 1]; FILE *f; int i, n, bad; if (!tie.fed && !tie.food && !tie.strokes && !tie.inner && !tie.basket) return;
    n = all_kept(k + 1); k[0] = (kept_t){ mark_of(data, len), { (s16)tie.fed, (s16)tie.strokes, (s16)tie.fed_on, (s16)tie.stroked_on, (s16)tie.food, (s16)(tie.inner | (tie.basket ? 0x4000 : 0)) } };
    if (!(f = fopen(FILE_ ".new", "wb"))) { rt_log("cat: cannot write " FILE_ "\n"); return; }
    fwrite("CAT1", 4, 1, f); fwrite(&k[0], sizeof k[0], 1, f); for (i = 1; i <= n && i < KEPT; i++) if (k[i].mark != k[0].mark) fwrite(&k[i], sizeof k[i], 1, f);
    bad = ferror(f); if (fclose(f) || bad) { remove(FILE_ ".new"); rt_log("cat: cannot write " FILE_ "\n"); } else { remove(FILE_); rename(FILE_ ".new", FILE_); say("kept"); }
}
void cat_read(const u8 *data, u32 len) {        /* a save was read; it counts when the farm starts with it */
    kept_t k[KEPT]; int i, n = all_kept(k); u32 mark = mark_of(data, len); if (getenv("HMBTN_CATKEEP") && (test_save = malloc(len))) { memcpy(test_save, data, len); test_len = len; } memset(&waits, 0, sizeof waits); waits.on = 1; for (i = 0; i < n; i++) if (k[i].mark == mark) { waits.k = k[i]; break; }
}
void cat_join(void);
void cat_start(void) {
    const char *s = getenv("HMBTN_CATTIE"); held = by_door = 0; memset(&tie, 0, sizeof tie);
    if (waits.on) { tie.fed = waits.k.v[0]; tie.strokes = waits.k.v[1]; tie.fed_on = waits.k.v[2]; tie.stroked_on = waits.k.v[3]; tie.food = waits.k.v[4]; tie.inner = waits.k.v[5] & 0x1FF; tie.basket = waits.k.v[5] >> 14 & 1; } waits.on = 0;
    if (s) sscanf(s, "%d,%d,%x", &tie.fed, &tie.strokes, (unsigned *)&tie.food);       /* tests */
    if ((s = getenv("HMBTN_CATBED"))) tie.basket = atoi(s);       /* tests */
    at_home = trust() == 2;     /* the game goes on in the morning: she has slept there */ if (getenv("HMBTN_CATHOME")) at_home = atoi(getenv("HMBTN_CATHOME"));
    say("the farm starts"); cat_join();
}

int cat_basket_sold(void) { return gpu_gl && port_cat && port_cathouse && port_catbasket && !tie.basket; }
void cat_basket_buy(void) { tie.basket = 1; say("he has bought the basket"); }

/* ------------------------------------------------------------ what is heard: she says something, she purrs */
#define RATE 44100
#define LONG (RATE * 9 / 10)
#define PURR (RATE * 5 / 2)
static float near_man(float x, float z); static u32 heard_; static float heard_loud; static int heard_purrs;
static float *mew[3], *purr; static struct { const float *w; int at, n; float l, r; } voice[2];
static void make_voice(void) {
    static int done; int k, i; float peak; if (done) return; done = 1; purr = calloc(PURR, sizeof(float));
    for (k = 0; k < 3; k++) {           /* a voice through a mouth that opens and closes again: m-i-a-u */
        static const float top[3] = { 690, 760, 610 }, last[3] = { .62f, .46f, .74f }; float ph = 0, a1 = 0, a2 = 0, b1 = 0, b2 = 0, c1 = 0, c2 = 0, *w = calloc(LONG, sizeof(float)); int n = (int)(last[k] * RATE); if (!w) return; peak = 1e-6f;
        for (i = 0; i < n; i++) {
            float t = (float)i / n, open = sinf(PI * powf(t, .75f)), hz = top[k] * (.74f + .26f * sinf(PI * fminf(t * 1.25f, 1)) - .20f * t * t) * (1 + .010f * sinf(i / 44100.0f * 2 * PI * 6.5f)), x = 0, y; int h; static const float amp[6] = { 1, .60f, .42f, .20f, .12f, .06f };
            ph += 2 * PI * hz / RATE; for (h = 0; h < 6; h++) x += amp[h] * sinf(ph * (h + 1)); x += .03f * (rnd() - .5f);
#define FORMANT(f_, bw, s1, s2) ({ float r_ = expf(-PI * (bw) / RATE), o_ = (1 - r_) * x + 2 * r_ * cosf(2 * PI * (f_) / RATE) * s1 - r_ * r_ * s2; s2 = s1; s1 = o_; o_; })
            y = FORMANT(520 + 620 * open, 160, a1, a2) + .7f * FORMANT(2300 - 750 * t, 260, b1, b2) * open + .25f * FORMANT(3700, 400, c1, c2) * open;
            w[i] = y * (1 - expf(-t * 26)) * (1 - powf(t, 5)) * (.35f + .65f * open); peak = fmaxf(peak, fabsf(w[i]));
        }
        for (i = 0; i < n; i++) w[i] *= 1 / peak; mew[k] = w;
    }
    if (purr) { float lo = 0, lo2 = 0; peak = 1e-6f; for (i = 0; i < PURR; i++) { float t = i / 44100.0f, breath = fmodf(t, 1.25f) / 1.25f, beat = fmodf(t * (breath < .5f ? 25.5f : 23.0f), 1), x = (rnd() - .5f) * fminf(beat * 10, 1) * expf(-beat * 6) * (breath < .5f ? 1 : .72f); lo += .10f * (x - lo); lo2 += .10f * (lo - lo2); purr[i] = (lo2 + .25f * lo) * fminf(1, t * 4) * fminf(1, (PURR - i) / 14000.0f); peak = fmaxf(peak, fabsf(purr[i])); } for (i = 0; i < PURR; i++) purr[i] = tanhf(2.6f * purr[i] / peak); }
}
static void sounds(int purrs, const float *p, float loud) {
    float dx = p[0] - me_[0], dz = p[2] - me_[2], d = near_man(p[0], p[2]), q = .7f * (dx * eye.m[0] + dz * eye.m[2]) / (hypotf(dx, dz) + 500); int k = (int)(rnd() * 3), i = purrs != 0; heard_++; heard_purrs = i; heard_loud = loud; make_voice();
    if (d > 4500 || !(purrs ? purr : mew[k])) return; loud /= 1 + d * d / (900.0f * 900.0f); voice[i].n = 0; voice[i].w = purrs ? purr : mew[k]; voice[i].at = 0; voice[i].l = loud * sqrtf(1 - q); voice[i].r = loud * sqrtf(1 + q); voice[i].n = purrs ? PURR : LONG;
}
void cat_sound(s16 *pcm, int frames) {
    int i, k, c; float m = spu_master() * port_cat; for (k = 0; k < 2; k++) for (i = 0; i < frames && voice[k].at < voice[k].n; i++) {
        float x = voice[k].w[voice[k].at++] * m * 9000; for (c = 0; c < 2; c++) { float y = pcm[i * 2 + c] + x * (c ? voice[k].r : voice[k].l); pcm[i * 2 + c] = (s16)(y > 32767 ? 32767 : y < -32768 ? -32768 : y); } }
}

/* ------------------------------------------------------------ where she can go */
static int yard(void) { float b[4]; if (!gpu_gl || !port_cat || !outdoors() || !on_farm()) return 0; wings_box(b); return b[2] > b[0]; }

/* his house, as large as he has built it: where its door is, where she sleeps - by the fire, or on a rug where there is none.
 * She goes there of an evening and when it rains or snows, once she trusts him altogether, and out again in the morning. */
#define FINE 60.0f
#define FN 120
static const struct { int map; float door[2], nest[2], dish[2]; } HOUSE[] = { { 80, { 1600, -800 }, { -830, 250 }, { -760, 640 } }, { 84, { 3200, -800 }, { 1450, -600 }, { 1430, -960 } }, { 88, { 3200, 800 }, { -1250, -720 }, { -1560, -900 } } };
static u8 floor_[FN][FN]; static int floor_map = -1;
void o11_800bdb88_orig(void);
extern int house_view;      /* 0: the first player's house, where her basket is */
static int house(void) { int m = (int)RD32(AREA_MAP) & ~3, i; if (house_view || !gpu_gl || !port_cat || !port_cathouse || !in_play() || outdoors() || RD16(AREA_PLACE) != 2) return -1; for (i = 0; i < 3; i++) if (HOUSE[i].map == m) return i; return -1; }
static void learn_floor(void) {         /* the game is asked for every place whether he could stand there; at its own time, between two of its steps */
    static u8 raw[FN][FN]; cpu_t was = cpu; u8 ground_[160], list[96]; int i, j, a, b, n = 0, m = (int)RD32(AREA_MAP) & ~3; Uint64 t0 = SDL_GetPerformanceCounter(); if (floor_map == m) return;
    memcpy(ground_, MP(GP + 580), sizeof ground_); memcpy(list, MP(0x80061ED8), sizeof list); SP -= 64;
    for (j = 0; j < FN; j++) for (i = 0; i < FN; i++) { WR32(SP + 32, (u32)(s32)((i + .5f - FN / 2) * FINE)); WR32(SP + 36, 0); WR32(SP + 40, (u32)(s32)((j + .5f - FN / 2) * FINE)); WR32(SP + 44, 0); A0 = SP + 32; A1 = 0xE080; o11_800bdb88_orig(); raw[j][i] = V0 == 0 && abs((s32)RD32(cpu.r[29] + 36)) < 60; n += raw[j][i]; }
    cpu = was; memcpy(MP(GP + 580), ground_, sizeof ground_); memcpy(MP(0x80061ED8), list, sizeof list); if (n < 100) return;
    for (j = 0; j < FN; j++) for (i = 0; i < FN; i++) { int ok = 1; for (b = -1; b <= 1; b++) for (a = -1; a <= 1; a++) ok &= i + a >= 0 && j + b >= 0 && i + a < FN && j + b < FN && raw[j + b][i + a]; floor_[j][i] = (u8)ok; }
    floor_map = m; rt_log("cat: house %d, %d places to stand on, looked at in %.1f ms\n", m, n, (SDL_GetPerformanceCounter() - t0) * 1000.0 / SDL_GetPerformanceFrequency());
    if (getenv("HMBTN_CATFLOOR")) for (j = FN - 1; j >= 0; j--) { char s[FN + 1]; for (i = 0; i < FN; i++) s[i] = floor_[j][i] ? '.' : raw[j][i] ? 'o' : '#'; s[FN] = 0; if (strpbrk(s, ".o")) rt_log("floor %5.0f %s\n", (j + .5f - FN / 2) * FINE, s); }
}
static int house_free(float x, float z) { int i = (int)floorf(x / FINE) + FN / 2, j = (int)floorf(z / FINE) + FN / 2; return i >= 0 && j >= 0 && i < FN && j < FN && floor_[j][i]; }
/* the largest house has a door between its two rooms: she slips through it on her way, as through a flap of her own */
static void furniture(void) {   /* what stands there for her: once he has bought the basket; the bowl comes with it */
    int h = house(); if (h < 0 || floor_map != ((int)RD32(AREA_MAP) & ~3)) { has_bed = 0; if (h < 0) { has_dish = 1; dish_[0] = OUTX; dish_[1] = OUTZ; } else has_dish = 0; return; }
    has_bed = port_catbasket && tie.basket; memcpy(bed_, HOUSE[h].nest, sizeof bed_); has_dish = port_catinner && tie.basket; memcpy(dish_, HOUSE[h].dish, sizeof dish_);
}
int water_sea(void), beach_free(float x, float z), beach_shore(float x, float z, float *y);      /* sand.c */
OVL_HOOK(11, 800bdb88, farm_settle_on_ground) {       /* he walks round them */
    static u32 good; u32 p = A0, mode = A1; float y_ = (float)(s32)RD32(A0 + 4), x = (float)(s32)RD32(p), z = (float)(s32)RD32(p + 8), u, w; int k; o11_800bdb88_orig(); if (V0 && (mode == 0xE080 || mode == 0xC080) && beach_free(x, z)) { A0 = p; A1 = 0; o11_800bdb88_orig(); }
    if (RD16(0x8009F78Eu) == 44) { if (!V0) { if (mode == 0xE080 && RD32(0x8005E524u)) good = RD32(0x8005E524u); } else if ((mode == 0xE080 || mode == 0xC080 || mode == 0xC000) && beach_shore(x, z, &y_)) { A0 = p; A1 = 0; o11_800bdb88_orig(); if (!water_sea() && (V0 || fabsf((float)(s32)RD32(p + 4) - y_) > 45)) { V0 = 1; return; }        /* with the first game's water only as far as its own sand goes */
        if (V0 || fabsf((float)(s32)RD32(p + 4) - y_) > 45) WR32(p + 4, (u32)(s32)y_); V0 = 0; if (good) WR32(0x8005E524u, good); } }        /* the piece he stands on is sand like the one before */
    if (V0 || (mode != 0xE080 && mode != 0xC080) || house() < 0) return; furniture(); u = (float)(s32)RD32(HERO); w = (float)(s32)RD32(HERO + 8);
    for (k = 0; k < 2; k++) if (k ? has_dish : has_bed) { const float *q = k ? dish_ : bed_; float d = hypotf(x - q[0], z - q[1]); if (d < (k ? 85 : 172) && d < hypotf(u - q[0], w - q[1])) { V0 = 1; return; } }
}
static float in_flap(const float *p) { return (floor_map == 88 && fabsf(p[0] + 1845) < 70) ? fmaxf(0, 1 - fmaxf(fabsf(p[2] - 80) - 90, 0) / 90) : 0; }       /* 1 in the middle of it, 0 before and behind */
static int flap(float x, float z) { return floor_map == 88 && fabsf(x + 1845) < 40 && z > -260 && z < 420; }
static int wants_in(void) { int t = RD16(0x80070CF8) * 60 + RD16(0x80070CFA); return port_cathouse && trust() == 2 && (RD8(0x8007AD00) || t >= 1080 || t < 360); }
static void box(float b[4]) { if (inside) { b[0] = b[1] = -FN / 2 * FINE; b[2] = b[3] = FN / 2 * FINE; } else wings_box(b); }
int cat_inside(void) { return house() >= 0 && floor_map == ((int)RD32(AREA_MAP) & ~3); }
int cat_ready(void) { return yard() || cat_inside(); }
static u32 heart; static int pals_lead(void);
#include "catlink.h"


int cat_bowl(float at[2]) { at[0] = OUTX; at[1] = OUTZ; return yard(); }
static int fenced(float x, float z) { return on_farm() && (x < -8280 || x > 13880 || z > 5880); }        /* she stays inside the farm's fence */
static int open_ground(float x, float z, float level) { float q[3]; if (inside) return house_free(x, z); return !fenced(x, z) && wings_spot(x, z, q) && fabsf(ground(x, z) - level) <= 60 && !weeds_at(x, z, 120) && !wild_at(x, z, 90) && !crops_at(x, z, 100); }
static int free_at(float x, float z, float level) {
    int i; if (near_man(x, z) < (trust() ? 120 : 190)) return 0;
    for (i = 0; i < nother; i++) if (hypotf(x - other[i].p[0], z - other[i].p[1]) < 190) return 0;
    if (has_dish && hypotf(x - BOWLX, z - BOWLZ) < 85) return 0; if (to_bed(x, z) < 150) return 0;
    return open_ground(x, z, level);
}
static float room(const cat_t *c, int dir, float most) { float d; for (d = 60; d < most; d += 60) if (!free_at(c->p[0] + WAY[dir][0] * d, c->p[2] + WAY[dir][1] * d, c->p[1])) break; return d - 60; }

/* the way to the bowl: how many steps it is from every place, counted from the bowl on till it gets to her */
#define CELL 90.0f
#define GRID 260
static u16 steps_[GRID][GRID]; static float gx, gz; static int gw, gh; static u32 way_at; static float way_to[2] = { OUTX, OUTZ };
static int cell_of(float x, float z, int *i, int *j) { *i = (int)floorf((x - gx) / CELL); *j = (int)floorf((z - gz) / CELL); return *i >= 0 && *j >= 0 && *i < gw && *j < gh; }
static int way_free(float x, float z, float level) { return to_bed(x, z) > 150 && near_man(x, z) > (trust() ? 165 : 260) && ((inside && flap(x, z)) || open_ground(x, z, level)); }       /* and round him */
static void find_way(const cat_t *c) {
    static u16 list[GRID * GRID][2]; int a = 0, n = 0, i, j, k, ti, tj; float b[4]; if (way_at && vblank_count - way_at < 240) return; way_at = vblank_count; box(b); gx = b[0]; gz = b[1]; gw = (int)((b[2] - b[0]) / CELL); gh = (int)((b[3] - b[1]) / CELL); if (gw > GRID) gw = GRID; if (gh > GRID) gh = GRID;
    memset(steps_, 0, sizeof steps_); if (!cell_of(c->p[0], c->p[2], &ti, &tj)) return;
    for (j = 0; j < gh; j++) for (i = 0; i < gw; i++) { float x = gx + (i + .5f) * CELL, z = gz + (j + .5f) * CELL, d = hypotf(x - way_to[0], z - way_to[1]); if ((d > 95 || way_to[0] != BOWLX) && (d < 185 || (d < 250 && to_bed(way_to[0], way_to[1]) < 1 && house_free((x + way_to[0]) / 2, (z + way_to[1]) / 2))) && way_free(x, z, ground(way_to[0], way_to[1]))) { steps_[j][i] = 1; list[n][0] = (u16)i; list[n++][1] = (u16)j; } }
    for (; a < n; a++) { i = list[a][0]; j = list[a][1]; if (abs(i - ti) + abs(j - tj) <= 1) { int far_ = steps_[j][i] + 6; for (; a < n && steps_[list[a][1]][list[a][0]] < far_; a++) { i = list[a][0]; j = list[a][1]; for (k = 0; k < 4; k++) { int u = i + (int)WAY[k][0], w = j + (int)WAY[k][1]; float x = gx + (u + .5f) * CELL, z = gz + (w + .5f) * CELL; if (u < 0 || w < 0 || u >= gw || w >= gh || steps_[w][u] || !way_free(x, z, ground(gx + (i + .5f) * CELL, gz + (j + .5f) * CELL))) continue; steps_[w][u] = steps_[j][i] + 1; list[n][0] = (u16)u; list[n++][1] = (u16)w; } } break; }
        for (k = 0; k < 4; k++) { int u = i + (int)WAY[k][0], w = j + (int)WAY[k][1]; float x = gx + (u + .5f) * CELL, z = gz + (w + .5f) * CELL; if (u < 0 || w < 0 || u >= gw || w >= gh || steps_[w][u] || !way_free(x, z, ground(gx + (i + .5f) * CELL, gz + (j + .5f) * CELL))) continue; steps_[w][u] = steps_[j][i] + 1; list[n][0] = (u16)u; list[n++][1] = (u16)w; } }
}

/* ------------------------------------------------------------ what she does */
/* how near the others come to a place within the next second and a half, if it moves on that way */
static float nearest(const cat_t *c, float vx, float vz) {
    float best = 1e9f; int i, t; for (i = 0; i < nother; i++) for (t = 0; t <= 90; t += 6) { float d = hypotf(c->p[0] + vx * t - other[i].p[0] - other[i].v[0] * t, c->p[2] + vz * t - other[i].p[1] - other[i].v[1] * t); if (d < best) best = d; }
    return best;
}
static int toward(const cat_t *c, float x, float z) { float dx = x - c->p[0], dz = z - c->p[2]; return fabsf(dx) > fabsf(dz) ? (dx > 0 ? 0 : 2) : dz > 0 ? 1 : 3; }
static void choose(cat_t *c) {          /* where to: anywhere there is room, seldom straight back */
    float w[4], sum = 0, r; int i; for (i = 0; i < 4; i++) { float d = room(c, i, 900); w[i] = d < 120 ? 0 : d * (i == c->dir ? 1.5f : (i ^ c->dir) == 2 ? .3f : 1); sum += w[i]; }
    if (sum <= 0) { c->state = STANDS; c->act = among(1, 2); return; }
    for (r = rnd() * sum, i = 0; i < 3 && r >= w[i]; i++) r -= w[i];
    c->dir = i; c->state = WALKS; c->act = among(1.5f, 6);
}
static void walk(cat_t *c, float s) {
    float x = c->p[0] + WAY[c->dir][0] * s, z = c->p[2] + WAY[c->dir][1] * s; int was = (int)(c->beat * 2);
    c->p[0] = x; c->p[2] = z; c->p[1] = ground(x, z); c->beat += s / ((port_catshape ? 114.0f : STRIDE) * (c->dash ? 1.9f : 1)); c->pic = (int)(c->beat * 6) % 6;
    if ((int)(c->beat * 2) != was) print_(c);
}
static void print_(const cat_t *c) {
    float x = c->p[0], z = c->p[2]; if (snow_ready()) { float a = 10, b = (int)(c->beat * 2) & 1 ? 17 : -17;      /* a cat puts the hind paw where the front one was */ b *= .6f; tracks_cat(x + WAY[c->dir][0] * a - WAY[c->dir][1] * b, z + WAY[c->dir][1] * a + WAY[c->dir][0] * b, WAY[c->dir][0], WAY[c->dir][1], 1); }
}
static int follow(cat_t *c, float s) {         /* a step on the way that was found; 0: there is none */
    int i, j, k, best = -1, n; float x, z; if (!cell_of(c->p[0], c->p[2], &i, &j)) return 0; n = steps_[j][i];
    for (k = 0; k < 4; k++) { int u = i + (int)WAY[k][0], w = j + (int)WAY[k][1], m; if (u < 0 || w < 0 || u >= gw || w >= gh || !(m = steps_[w][u]) || (n && m >= n)) continue; if (best < 0 || k == c->dir) best = k; }
    if (best < 0) return 0;
    x = gx + (i + .5f) * CELL; z = gz + (j + .5f) * CELL;       /* in the middle of the lane before she turns */
    if (best & 1) { if (fabsf(x - c->p[0]) > s * 1.5f) best = x > c->p[0] ? 0 : 2; } else if (fabsf(z - c->p[2]) > s * 1.5f) best = z > c->p[2] ? 1 : 3;
    c->dir = best;
    if (!free_at(c->p[0] + WAY[best][0] * s, c->p[2] + WAY[best][1] * s, c->p[1]) && hypotf(c->p[0] + WAY[best][0] * s - BOWLX, c->p[2] + WAY[best][1] * s - BOWLZ) > 85) { for (k = 0; k < nother; k++) if (hypotf(c->p[0] - other[k].p[0], c->p[2] - other[k].p[1]) < 230) break; if (k < nother || hypotf(c->p[0] - hero[0], c->p[2] - hero[2]) < 200) { c->pic = 6; if (vblank_count - way_at > 40) way_at = 0; return 2; } }
    walk(c, s); return 1;
}
static int come(cat_t *c, int shy, float flee) {       /* on the way to the bowl; 0: not now */
    int i, j, k, n; float s = SPEED * DT * 1.7f, d = hypotf(c->p[0] - BOWLX, c->p[2] - BOWLZ);
    if (shy && near_man(BOWLX, BOWLZ) < flee + 160) return 0;        /* she waits until he is gone */
    if (!cell_of(c->p[0], c->p[2], &i, &j) || !gw) { find_way(c); if (!cell_of(c->p[0], c->p[2], &i, &j)) return 0; }
    if (!c->comes) { way_at = 0; way_to[0] = BOWLX; way_to[1] = BOWLZ; if (shy == 0 || rnd() < .5f) sounds(0, c->p, .5f); } c->comes = 1; find_way(c); cell_of(c->p[0], c->p[2], &i, &j); n = steps_[j][i];
    if (d < 190 && (n == 1 || d < 130)) { c->state = EATS; c->act = 9; c->dir = toward(c, BOWLX, BOWLZ); c->beat = 0; return 1; }
    k = follow(c, s); if (!k && n == 1) { c->dir = toward(c, BOWLX, BOWLZ); walk(c, s); k = 1; }       /* the last steps, to where she reaches it */ if (!k) return 0; c->state = k == 2 ? STANDS : WALKS; c->act = 1; return 1;
}
static void run_from(cat_t *c, float x, float z, float quick) {     /* to where it is farthest from him, as long as there is room */
    int i, to = -1; float best = -1e9f; for (i = 0; i < 4; i++) { float r = room(c, i, 420), d; if (r < 120) continue; d = hypotf(c->p[0] + WAY[i][0] * r - x, c->p[2] + WAY[i][1] * r - z) + (i == c->dir ? 60 : 0); if (d > best) { best = d; to = i; } }
    if (to >= 0) { c->dir = to; c->state = WALKS; c->hurry = quick; c->act = quick + among(.1f, .4f); c->comes = 0; }
}
/* ------------------------------------------------------------ playing: with a butterfly that is there, or with something small in the grass.
 * She creeps up to it, wiggles, leaps - and a butterfly gets away every time */
static int fair(void) { int w = RD8(0x8007AD00), t = RD16(0x80070CF8) * 60 + RD16(0x80070CFA); return port_catplays && (w == 0 || getenv("HMBTN_CATPLAY")) && t >= 330 && t < 1170; }
static int lands_well(const cat_t *c, float x, float z) { int i; for (i = 1; i <= 4; i++) if (!free_at(c->p[0] + (x - c->p[0]) * i / 4, c->p[2] + (z - c->p[2]) * i / 4, c->p[1])) return 0; return 1; }
static int in_grass(cat_t *c, float from, float to) {       /* there it has moved */
    int k; for (k = 0; k < 24; k++) { float a = among(0, 2 * PI), d = among(from, to), x = c->p[0] + cosf(a) * d, z = c->p[2] + sinf(a) * d; if (wings_grass(x, z) && lands_well(c, x, z)) { c->to[0] = x; c->to[1] = z; return 1; } } return 0;
}
static int only = -1;      /* tests: HMBTN_CATPLAY=1 plays all the time, 2 only with butterflies, 3 only in the grass */
static int look_round(cat_t *c) {   /* is there something here? */
    float p[3], d, best = 1100; int i, k; if (only < 0) only = getenv("HMBTN_CATPLAY") ? atoi(getenv("HMBTN_CATPLAY")) : 0;       /* tests: 1 plays all the time, 2 only butterflies, 3 only in the grass */
    if ((c->fun > 0 && !only) || !fair()) return 0; c->prey = -1;
    if (only != 3) for (i = 0; (k = wings_fly(i, p)) >= 0; i++) if (k && (d = hypotf(p[0] - c->p[0], p[2] - c->p[2])) < best && lands_well(c, p[0] - (p[0] - c->p[0]) / d * 90, p[2] - (p[2] - c->p[2]) / d * 90)) { best = d; c->prey = i; }
    if (c->prey < 0 && (only == 2 || (RD16(SEASON) & 3) == 3 || !in_grass(c, 260, 420))) return 0;
    c->state = PLAYS; c->game = SNEAKS; c->act = 13; c->tries = 2 + (int)(rnd() * 3); c->comes = 0; if (getenv("HMBTN_CATLOG")) rt_log("cat: at %u she sees %s\n", vblank_count, c->prey < 0 ? "something in the grass" : "a butterfly"); return 1;
}
static int plays(cat_t *c) {        /* here, or where the grass and the butterflies are */
    float p[3], to[2] = { 0, 0 }, b[4], best = 1e9f, d; int i, k, bug, n = 0; if (look_round(c)) return 1; if ((c->fun > 0 && !only) || !fair()) return 0; if (c != cat) { c->fun = 5; return 0; }
    wings_box(b); bug = only == 3 || (only != 2 && rnd() < .4f);
    if (!bug) for (i = 0; (k = wings_fly(i, p)) >= 0; i++) if (k && (d = hypotf(p[0] - c->p[0], p[2] - c->p[2]) * among(.7f, 1.3f)) < best && d < 4200 && free_at(p[0], p[2], ground(p[0], p[2]))) { best = d; to[0] = p[0]; to[1] = p[2]; n = 1; }
    if (!n && only != 2 && (RD16(SEASON) & 3) != 3) for (i = 0; i < 160; i++) { float a = among(0, 2 * PI), x, z; d = among(400, 3800); x = c->p[0] + cosf(a) * d; z = c->p[2] + sinf(a) * d; if (d < best && wings_grass(x, z) && wings_grass(x + 250, z) && wings_grass(x - 250, z) && wings_grass(x, z + 250) && wings_grass(x, z - 250) && free_at(x, z, ground(x, z))) { best = d; to[0] = x; to[1] = z; n = 1; } }
    if (n) { way_to[0] = to[0]; way_to[1] = to[1]; way_at = 0; find_way(c); if (!cell_of(c->p[0], c->p[2], &i, &k) || !steps_[k][i]) n = 0; }
    if (!n) { c->fun = 6; return 0; }
    c->state = PLAYS; c->game = GOES; c->act = 40; c->comes = 0; c->prey = -1; if (getenv("HMBTN_CATLOG")) rt_log("cat: at %u she goes to play %.0f away\n", vblank_count, hypotf(to[0] - c->p[0], to[1] - c->p[2])); return 1;
}
static void enough(cat_t *c) { c->fun = among(25, 70); c->up = 0; c->state = rnd() < .5f ? WASHES : SITS; c->act = among(3, 6); c->beat = 0; }
static void leap(cat_t *c, float x, float z, float high) {      /* no further than she can, and not into something */
    float dx = x - c->p[0], dz = z - c->p[2], l = hypotf(dx, dz) + 1e-3f, m = fminf(l, 300); while (m > 30 && !lands_well(c, c->p[0] + dx / l * m, c->p[2] + dz / l * m)) m -= 40; if (m < 0) m = 0;
    c->from[0] = c->p[0]; c->from[1] = c->p[2]; c->to[0] = c->p[0] + dx / l * m; c->to[1] = c->p[2] + dz / l * m; c->high = high; c->game = LEAPS; c->beat = 0; if (l > 40) c->dir = toward(c, x, z);
}
static void play(cat_t *c) {
    float p[3], d = 0, h = 0, s; int k = 0; c->beat += c->game == SNEAKS || c->game == CHASES ? 0 : DT;
    if (c->game == LEAPS) {
        const float T = .36f + .0006f * c->high; float t = c->beat / T; if (t > 1) t = 1;
        c->p[0] = c->from[0] + (c->to[0] - c->from[0]) * t; c->p[2] = c->from[1] + (c->to[1] - c->from[1]) * t; c->p[1] = ground(c->p[0], c->p[2]); c->up = 4 * c->high * t * (1 - t); c->pic = t < .55f ? 17 : 18;
        if (c->prey >= 0 && t > .30f && wings_fly(c->prey, p) > 0 && hypotf(p[0] - c->p[0], p[2] - c->p[2]) < 170) { static u32 last; if (vblank_count - last > 30) { last = vblank_count; wings_shoo(c->prey, c->p); } }
        if (t >= 1) { c->up = 0; c->game = HAS_IT; c->act = c->prey < 0 ? among(.5f, 1.3f) : among(.3f, .6f); c->beat = 0; c->tries--; } return;
    }
    if (c->prey >= 0 && (c->game == SNEAKS || c->game == CHASES) && vblank_count % 16 == 0) { int i; float b = 1e9f, q[3]; for (i = 0; (k = wings_fly(i, q)) >= 0; i++) if (k && (d = hypotf(q[0] - c->p[0], q[2] - c->p[2])) < b * (i == c->prey ? 1.4f : 1) && lands_well(c, q[0] - (q[0] - c->p[0]) / (d + 1) * 60, q[2] - (q[2] - c->p[2]) / (d + 1) * 60)) { b = d; if (d < 700) c->prey = i; } }       /* the nearest one is the best */
    if (c->game == GOES) {
        if (c->act < 0) { enough(c); return; }
        if (vblank_count % 40 == 0 || hypotf(way_to[0] - c->p[0], way_to[1] - c->p[2]) < 200) { float f = c->fun; c->fun = 0; if (look_round(c)) return; c->fun = f; if (hypotf(way_to[0] - c->p[0], way_to[1] - c->p[2]) < 200) { enough(c); return; } }
        find_way(c); if (!follow(c, SPEED * DT * 1.5f)) enough(c); return;
    }
    if (c->prey >= 0) { k = wings_fly(c->prey, p); if (k <= 0) { enough(c); return; } d = hypotf(p[0] - c->p[0], p[2] - c->p[2]); h = c->p[1] - p[1]; }
    else { p[0] = c->to[0]; p[2] = c->to[1]; d = hypotf(p[0] - c->p[0], p[2] - c->p[2]); }
    if (c->game == HAS_IT) {
        c->pic = 19; if (c->act >= 0) return; if (c->tries <= 0 || !fair()) { enough(c); return; }
        if (c->prey < 0) { if (!in_grass(c, 110, 260)) { enough(c); return; } c->dir = toward(c, c->to[0], c->to[1]); c->game = WIGGLES; c->act = among(.35f, .9f); c->beat = 0; }
        else { c->game = CHASES; c->act = 3.5f; } return;
    }
    if (c->game == WIGGLES) {
        c->pic = 15 + ((int)(c->beat * 9) & 1); if (d > 30) c->dir = toward(c, p[0], p[2]);
        if (c->act < 0) { if (d > 420) { c->game = CHASES; c->act = 3; } else leap(c, p[0], p[2], c->prey < 0 ? among(60, 95) : fminf(fmaxf(h - 60, 70), 200)); } return;
    }
    if (c->game == STRIKES) { c->pic = 20 + ((int)(c->beat * 5.5f) & 1); if (d > 30) c->dir = toward(c, p[0], p[2]); if (c->act < 0 || d > 260) { wings_shoo(c->prey, c->p); c->tries--; c->game = c->tries > 0 ? CHASES : HAS_IT; c->act = c->tries > 0 ? 3 : 0; c->beat = 0; } return; }
    /* on the way there */
    if (c->act < 0 || d > 1300) { enough(c); return; }
    if (c->prey >= 0 && k == 2 && d < 130 && h < 330) { c->game = STRIKES; c->act = among(.9f, 1.8f); c->beat = 0; return; }
    if (d < (c->game == CHASES ? 210 : 235)) { if (c->game == CHASES && c->prey >= 0 && h > 420) { c->pic = 7 + ((vblank_count / 40) & 1); return; } c->game = WIGGLES; c->act = c->prey < 0 || k == 1 ? among(.7f, 1.4f) : .25f; c->beat = 0; return; }
    s = SPEED * DT * (c->game == CHASES ? 2.4f : d > 480 ? 1.5f : .75f);
    { float dx = p[0] - c->p[0], dz = p[2] - c->p[2]; int a = fabsf(dx) > 45 || fabsf(dx) > fabsf(dz) ? (dx > 0 ? 0 : 2) : -1, b = fabsf(dz) > 45 || a < 0 ? (dz > 0 ? 1 : 3) : -1, to = c->dir == a || c->dir == b ? c->dir : fabsf(dx) > fabsf(dz) && a >= 0 ? a : b >= 0 ? b : a;
      if (!free_at(c->p[0] + WAY[to][0] * (s + 60), c->p[2] + WAY[to][1] * (s + 60), c->p[1])) { to = to == a ? b : a; if (to < 0 || !free_at(c->p[0] + WAY[to][0] * (s + 60), c->p[2] + WAY[to][1] * (s + 60), c->p[1])) { enough(c); return; } }
      c->dir = to; walk(c, s); if (c->game == SNEAKS && d <= 480) c->pic = 15 + ((int)(c->beat * 4) & 1); }
}
/* ------------------------------------------------------------ in his house */
#define THERE 26
static float gone_, awake, comes_in;        /* till she says something at the door; in the morning: how long she sleeps on; till she comes in */
static int sees(const view_t *v_, float x, float z) {
    const view_t eye = *v_; float a = eye.m[0] * x + eye.m[2] * z + eye.t[0], b = eye.m[3] * x + eye.m[5] * z + eye.t[1], d = eye.m[6] * x + eye.m[8] * z + eye.t[2]; if (d < eye.h * .5f) return 0; a = a * eye.h / d; b = b * eye.h / d; return fabsf(a) < (eye.x2 - eye.x1) * .5f + 25 && b > (eye.y1 - eye.y2) * .5f - 20 && b < (eye.y2 - eye.y1) * .5f + 50;
}
static int in_sight(float x, float z) { return sees(&eye, x, z) || (him_here && sees(&his_eye, x, z)); }       /* does he see that place? */
static int goes_in(cat_t *c) {          /* outside, when it is time: to the door, and there she waits; as soon as nobody looks she is inside */
    float x = OUTX + 320, z = OUTZ - 100, d = hypotf(c->p[0] - x, c->p[2] - z); int i, k; if (!wants_in()) { gone_ = 0; return 0; }
    if (!in_sight(c->p[0], c->p[2]) && !in_sight(x, z)) { at_home = 1; ncat = 0; say("nobody looks: she is in the house"); return 1; }
    if (d < 150 && c->state != WALKS) { if ((c->state != SITS && c->state != WASHES) || c->act < 0) { c->state = c->state == SITS && rnd() < .5f ? WASHES : SITS; c->act = among(5, 12); c->beat = 0; } if ((gone_ -= DT) < 0) { gone_ = among(14, 28); sounds(0, c->p, .5f); }
        c->beat += DT; if (c->state == SITS) { c->pic = 13; if (hypotf(c->p[0] - hero[0], c->p[2] - hero[2]) < 900) c->dir = toward(c, hero[0], hero[2]); } else c->pic = 22 + ((int)(c->beat * 3) & 1); return 1; }
    if (d < 40) { c->state = SITS; c->act = among(5, 12); return 1; }
    if (way_to[0] != x || way_to[1] != z || !gw) { way_to[0] = x; way_to[1] = z; way_at = 0; } find_way(c); if (!cell_of(c->p[0], c->p[2], &i, &k)) return 0;
    if (steps_[k][i] == 1) { c->state = SITS; c->act = among(5, 12); return 1; }
    k = follow(c, SPEED * DT * 1.5f); if (!k) return 0; c->state = k == 2 ? STANDS : WALKS; c->act = 1; return 1;
}
static int goto_(cat_t *c, float x, float z, float s) {      /* 1 on the way, 2 there, 0 no way */
    float dx = x - c->p[0], dz = z - c->p[2]; int i, j, k; if (fabsf(dx) < 3 && fabsf(dz) < 3) return 2;
    if (way_to[0] != x || way_to[1] != z || !gw) { way_to[0] = x; way_to[1] = z; way_at = 0; } find_way(c); cell_of(c->p[0], c->p[2], &i, &j);
    if (fabsf(dx) + fabsf(dz) < 100 || steps_[j][i] == 1 || (to_bed(x, z) < 1 && to_bed(c->p[0], c->p[2]) < 200)) {        /* the last steps straight to the very spot */
        int a = fabsf(dx) >= 3 && ((c->dir & 1) == 0 || fabsf(dz) < 3); c->dir = a ? (dx > 0 ? 0 : 2) : dz > 0 ? 1 : 3; k = c->dir; if (hypotf(c->p[0] + WAY[k][0] * 60 - hero[0], c->p[2] + WAY[k][1] * 60 - hero[2]) < 110) { c->pic = 6; return 1; } walk(c, fminf(s, fabsf(a ? dx : dz))); return 1; }
    k = follow(c, s); return k ? 1 : 0;
}
static void live_home(cat_t *c) {
    const float *door = HOUSE[house()].door, *nest = HOUSE[house()].nest; float s = SPEED * DT * (c->hurry > 0 ? 2.2f : 1), hd = hypotf(c->p[0] - hero[0], c->p[2] - hero[2]); int k, leaves = !wants_in(), hungry = has_dish && tie.inner && c->still <= 0;
    c->hurry -= DT; c->act -= DT; c->still -= DT; c->fun -= DT; c->up = 0; if (leaves) awake -= DT;
    if (c->state != GOES_OUT && c->state != COMES_IN) { c->shown = 1 - in_flap(c->p); if (c->shown < 1) { float z = way_to[1]; c->dir = z > c->p[2] ? 1 : 3; c->state = WALKS; c->act = 1; if (hypotf(c->p[0] - hero[0], c->p[2] + WAY[c->dir][1] * 60 - hero[2]) > 130) walk(c, s); else c->pic = 6; return; } }        /* never to stay in it */
    if (c->state == STROKED) {
        c->beat += DT; if (c->nap > 0) { c->pic = 26 + ((int)(c->beat * .9f) & 1); if (c->act < 0) { c->state = SLEEPS; c->act = among(40, 90); } }
        else { c->pic = 11 + ((int)(c->beat * 2.2f) & 1); if (c->act < 0) { c->state = SITS; c->act = among(2, 5); } } return; }
    if (c->state == GOES_OUT) {         /* over the mat and through the door */
        c->dir = 0; walk(c, s); c->shown = fminf(1, fmaxf(0, (door[0] + 130 - c->p[0]) / 130)); if (c->p[0] > door[0] + 130) { at_home = 0; by_door = 1; ncat = 0; say("she goes out"); } return; }
    if (c->state == COMES_IN) { c->dir = 2; walk(c, s); c->shown = fminf(1, fmaxf(0, (door[0] + 130 - c->p[0]) / 130)); if (c->p[0] < door[0] - 260) { c->shown = 1; c->state = SITS; c->act = among(2, 4); if (hd < 1500 && rnd() < .6f) sounds(0, c->p, .45f); } return; }
    if (c->state == EATS) {
        c->beat += DT; c->pic = 9 + ((int)(c->beat * 3.2f) & 1); if (!tie.inner || !has_dish) { c->state = SITS; c->act = 3; } else if (c->act < 0) { eaten(&tie.inner); c->state = WASHES; c->act = among(4, 7); c->beat = 0; c->fun = leaves ? among(4, 9) : among(2, 6); } c->comes = 0; return; }
    if (c->state == SLEEPS) {
        c->beat += DT; c->nap = 1; if (hungry && c->act > 1.5f) c->act = 1.5f; c->dir = 1; c->pic = 26 + ((int)(c->beat * .55f) & 1);
        if (c->act < 0 || (leaves && awake < 0)) { c->nap = 0; c->state = STRETCHES; c->act = among(1.4f, 2.2f); c->fun = leaves ? among(3, 8) : among(20, 45); } return; }
    c->nap = 0; if (hd < 125 && hero_moves > 40 && c->hurry <= 0) run_from(c, hero[0], hero[2], .30f);        /* she lets him pass */
    if (nother && c->hurry <= 0 && nearest(c, 0, 0) < 170) { int i, m = 0; for (i = 1; i < nother; i++) if (hypotf(other[i].p[0] - c->p[0], other[i].p[1] - c->p[2]) < hypotf(other[m].p[0] - c->p[0], other[m].p[1] - c->p[2])) m = i; run_from(c, other[m].p[0], other[m].p[1], .5f); }
    if (c->state == WASHES) { c->beat += DT; c->pic = 22 + ((int)(c->beat * 3) & 1); if (c->act < 0) { c->state = STANDS; c->act = 1; c->pic = 6; } return; }
    if (c->state == STRETCHES) { c->pic = 24; if (c->act < 0) { c->state = STANDS; c->act = .4f; c->pic = 6; } return; }
    if (to_bed(c->p[0], c->p[2]) < 152 && !(c->fun < 0 && !leaves && !hungry)) {      /* out of the basket, over its edge */
        const float *to = hungry ? dish_ : leaves ? door : 0; float dx = c->p[0] - bed_[0], dz = c->p[2] - bed_[1], best = -1e9f; int i; k = -1;
        if (fabsf(dx) + fabsf(dz) > 8) k = fabsf(dx) > fabsf(dz) ? (dx > 0 ? 0 : 2) : dz > 0 ? 1 : 3;
        else for (i = 0; i < 4; i++) { float x = bed_[0] + WAY[i][0] * 215, z = bed_[1] + WAY[i][1] * 215, d = near_man(x, z), f; if (d < 150 || !house_free(x, z)) continue; f = (to ? -hypotf(x - to[0], z - to[1]) : 0) + fminf(d, 400) * .5f; if (f > best) { best = f; k = i; } }
        if (k < 0 || hypotf(c->p[0] + WAY[k][0] * 60 - hero[0], c->p[2] + WAY[k][1] * 60 - hero[2]) < 105) { c->pic = 13; c->state = SITS; c->act = .5f; return; }
        c->dir = k; c->state = WALKS; c->act = 1; walk(c, s); return; }
    if (hungry && c->hurry <= 0) { if (come(c, 0, 0)) return; c->still = 15; c->comes = 0; }
    if (c->fun < 0 && c->hurry <= 0 && (c->state == WALKS || c->act < 0)) {      /* she has had enough: to sleep, or out */
        float x = leaves ? door[0] - 160 : nest[0], z = leaves ? door[1] : nest[1]; k = goto_(c, x, z, s); if (k) c->state = WALKS, c->act = 1;
        if (k == 2) { if (leaves) c->state = GOES_OUT; else { c->state = SLEEPS; c->act = among(60, 150); c->beat = 0; } }
        if (k) return; }
    if (c->state == SITS) { c->pic = 13; if (hd < 700) c->dir = toward(c, hero[0], hero[2]); if (c->act < 0) { if (rnd() < .45f) { c->state = WASHES; c->act = among(3, 6); c->beat = 0; } else choose(c); } return; }
    if (c->state == WALKS) {
        if (!free_at(c->p[0] + WAY[c->dir][0] * (s + 60), c->p[2] + WAY[c->dir][1] * (s + 60), 0)) { choose(c); if (c->state != WALKS) c->pic = 6; return; }
        walk(c, s); if (c->act < 0 && c->hurry <= 0) { c->state = rnd() < .6f ? SITS : STANDS; c->act = among(2, 7); c->look = among(.4f, 1.5f); c->pic = 6; } return; }
    if ((c->look -= DT) < 0) { c->pic = c->pic == 6 ? 7 + (rnd() < .5f) : 6; c->look = c->pic == 6 ? among(.8f, 3) : among(.7f, 1.8f); }
    if (c->act < 0) choose(c);
}
static void appear(int how) {        /* there she sleeps, or she comes in just now */
    cat_t *c = &cat[0]; const float *p = how == SLEEPS ? HOUSE[house()].nest : HOUSE[house()].door; memset(c, 0, sizeof *c); c->coat = -1; c->state = how; c->p[0] = p[0] + (how == COMES_IN ? 130 : 0); c->p[2] = p[1]; c->dir = how == SLEEPS ? 1 : 2; c->pic = how == SLEEPS ? 26 : 0; c->shown = how == SLEEPS; c->act = among(50, 120); c->fun = among(14, 30); c->look = 1; c->face = c->dir * PI / 2; ncat = 1; at_home = 1; way_at = 0; awake = among(9, 16); say(how == SLEEPS ? "she sleeps in his house" : "she comes into the house");
}
static void at_his_house(u32 d) {
    if (ncat || trust() < 2 || !wants_in() || elsewhere()) return; if (near_man(HOUSE[house()].door[0], HOUSE[house()].door[1]) < 420) return; comes_in -= d * DT; if (comes_in <= 0) { comes_in = 3; appear(COMES_IN); }
}
void f_8001fabc(void);
#include "pals.h"
static int pals_lead(void) { return pal.on && pal.drives; }
static void live(cat_t *c) {
    float s = SPEED * DT * (c->hurry <= 0 ? 1 : c->dash ? 4.5f : 2.3f), near_, hd = hypotf(c->p[0] - hero[0], c->p[2] - hero[2]), flee = 700 - 120.0f * tie.fed; int i, T = trust(), mine = c == cat, hurried = c->hurry > 0;
    c->hurry -= DT; c->act -= DT; c->still -= DT; c->fun -= DT; if (c->hurry <= 0) c->dash = 0;
    if (c->state == PLAYS && c->up > 0) { play(c); return; }       /* in the air nothing else counts */
    if (c->state == STROKED) { if (pal.on) pals_end(40); c->nap = 0; c->beat += DT; c->pic = 11 + ((int)(c->beat * 2.2f) & 1); if (c->act < 0) { c->state = SITS; c->act = among(2, 5); } return; }
    if (pal.on && !T && hd < flee) pals_end(20);
    if (pals(c)) return;
    near_ = nother ? nearest(c, c->state == WALKS ? WAY[c->dir][0] * s : 0, c->state == WALKS ? WAY[c->dir][1] * s : 0) : 1e9f;
    if (near_ < 230 && c->hurry < .5f) {        /* the dog is coming: out of its way, wherever that leaves the most room */
        int to = -1; float best = near_ + 25; for (i = 0; i < 4; i++) { float q = SPEED * DT * 2.3f, d; if (room(c, i, 300) < 180) continue; d = nearest(c, WAY[i][0] * q, WAY[i][1] * q); if (d > best) { best = d; to = i; } }
        if (to >= 0) { c->dir = to; c->state = WALKS; c->hurry = .9f; c->act = among(1.2f, 2.5f); c->comes = 0; }
    }
    if (!T && hd < flee && c->hurry < .25f) { run_from(c, hero[0], hero[2], .7f); c->dash = c->hurry > .25f; }        /* she does not know him yet */
    else if (T && hd < 125 && hero_moves > 40 && c->hurry <= 0) run_from(c, hero[0], hero[2], .30f);       /* she lets him pass */
    if (c->state == EATS) {
        c->beat += DT; c->pic = 9 + ((int)(c->beat * 3.2f) & 1); if (!tie.food) { c->state = SITS; c->act = 3; } else if (c->act < 0) { eaten(&tie.food); c->comes = 0; c->state = SITS; c->act = among(4, 9); c->dir = 3; } return; }
    if (T && c->hurry <= 0 && (c->state == STANDS || c->state == WALKS) && c->still <= 0 && hd < 340 && hd > 125) { c->state = SITS; c->act = among(7, 12); c->still = c->act + 9; if (mine && rnd() < .5f) sounds(0, c->p, .55f); }       /* there he is: she sits down and looks at him, and after a while goes on */
    if (mine && tie.food && c->hurry <= 0 && (T || hd > flee + 60) && come(c, !T, flee)) return;
    if (mine && (c->state != PLAYS || c->game == GOES) && c->hurry <= 0 && goes_in(c)) return;
    c->comes = 0;
    if (c->state == PLAYS) { play(c); return; }
    if (c->state == WASHES) { c->beat += DT; c->pic = 22 + ((int)(c->beat * 3) & 1); if (c->act < 0) { c->state = STANDS; c->act = 1; c->pic = 6; } return; }
    if (c->state == STRETCHES) { c->pic = 24; if (c->act < 0) choose(c); return; }
    if (c->act < 0 && c->hurry <= 0 && c->state != EATS && rnd() < .6f && plays(c)) return;
    if (c->state == SITS) { c->pic = 13; if (hd < 500) c->dir = toward(c, hero[0], hero[2]); if (c->act < 0) { float r = rnd(); if (r < .30f) { c->state = WASHES; c->act = among(3, 6); c->beat = 0; } else if (r < .48f) { c->state = STRETCHES; c->act = among(1.2f, 2); } else choose(c); } return; }
    if (c->state == WALKS) {
        float x = c->p[0] + WAY[c->dir][0] * s, z = c->p[2] + WAY[c->dir][1] * s;
        if (!free_at(x + WAY[c->dir][0] * 60, z + WAY[c->dir][1] * 60, c->p[1])) { if (c->hurry > 0 && room(c, c->dir, 130) < 60) c->hurry = 0; choose(c); if (c->state != WALKS) c->pic = 6; return; }
        walk(c, s);
        if (hurried && c->hurry <= 0 && !T && hd < flee + 500) { c->state = STANDS; c->act = among(1.5f, 4); c->look = c->act; c->pic = 6; c->dir = toward(c, hero[0], hero[2]); return; }       /* she looks back at him */
        if (c->act < 0 && c->hurry <= 0) { if (rnd() < .4f) choose(c); else { c->state = rnd() < .3f ? SITS : STANDS; c->act = among(2, 8); c->look = among(.4f, 1.5f); c->pic = 6; } }
        return;
    }
    if ((c->look -= DT) < 0) { c->pic = c->pic == 6 ? 7 + (rnd() < .5f) : 6; c->look = c->pic == 6 ? among(.8f, 3) : among(.7f, 1.8f); }
    if (c->act < 0) choose(c);
}
static void settle(int i) {
    float b[4], q[3]; int k, door = i == 0 && (by_door || (trust() && rnd() < .5f)); cat_t *c = &cat[i]; const char *s = getenv("HMBTN_CATAT"); static float at[2]; int test = s && sscanf(s, "%f,%f", &at[0], &at[1]) == 2;      /* tests: about where */
    memset(c, 0, sizeof *c); c->shown = 1; c->coat = i ? (port_catcoat + i) & 3 : -1; c->pic = 6; c->act = among(.5f, 3); c->dir = (int)(rnd() * 4) & 3; c->look = 1; c->fun = among(8, 30); wings_box(b); if (!test && door) { test = 1; at[0] = OUTX + 320; at[1] = OUTZ - 100; }
    for (k = 0; k < 600; k++) { float x = test ? at[0] + among(-300, 300) : among(b[0], b[2]), z = test ? at[1] + among(-300, 300) : among(b[1], b[3]); if (!wings_spot(x, z, q) || !free_at(x, z, ground(x, z)) || (!test && near_man(x, z) < 700)) continue; c->p[0] = x; c->p[2] = z; c->p[1] = ground(x, z); if (room(c, 0, 300) + room(c, 1, 300) + room(c, 2, 300) + room(c, 3, 300) < 400) continue; ncat = i + 1; c->face = c->dir * PI / 2; break; }
}
static void others(const view_t *v, u32 d) {
    float f[24][4]; const wall_t *w; int i, j, n; flats_cards(v, &w); n = flats_feet(f, 24);
    typeof(other[0]) was[24]; int nwas = nother; memcpy(was, other, sizeof was); nother = 0;
    for (i = 0; i < n; i++) {
        if (hypotf(f[i][0] - hero[0], f[i][2] - hero[2]) < 90) continue;       /* that is he himself */
        if (him_here && hypotf(f[i][0] - him[0], f[i][2] - him[2]) < 90) continue;
        if (pals_dog(f[i][0], f[i][2])) continue;
        other[nother].p[0] = f[i][0]; other[nother].p[1] = f[i][2]; other[nother].v[0] = other[nother].v[1] = 0;
        for (j = 0; j < nwas; j++) if (hypotf(was[j].p[0] - f[i][0], was[j].p[1] - f[i][2]) < 14 * (float)(d + 1)) { int k; for (k = 0; k < 2; k++) other[nother].v[k] = was[j].v[k] * .7f + .3f * (other[nother].p[k] - was[j].p[k]) / (float)(d ? d : 1); break; }
        nother++;
    }
}
static float turn_to(float a, float b) { return fmodf(b - a + 9 * PI, 2 * PI) - PI; }
int cat_step(const view_t *v) {
    static u32 since; static int was = -1, land; float p[3]; int i, now = RD16(AREA_MAP) * 64 + RD16(SEASON + 2), want = getenv("HMBTN_CATS") ? atoi(getenv("HMBTN_CATS")) : 1; u32 d = vblank_count - since;
    if (!cat_ready() || (link_role == 2 && (!his.turn || not_yet()))) { ncat = 0; was = -1; return 0; } inside = !yard(); furniture(); { float q[3]; int f, h = link_him(q, &f) && his.here == inside + 1; if (h) { if (him_here && d && d < 30) him_moves += (hypotf(q[0] - him[0], q[2] - him[2]) / d * 60 - him_moves) * .3f; else if (!him_here) him_moves = 0; if (d || !him_here) memcpy(him, q, sizeof him); his_faces = f; } him_here = h; }
    if (!d && was == now) return ncat + has_bed + has_dish;
    eye = *v; since = vblank_count; for (i = 0; i < 3; i++) p[i] = (float)(s32)RD32(HERO + i * 4);
    if (d < 30) hero_moves += (hypotf(p[0] - hero[0], p[2] - hero[2]) / d * 60 - hero_moves) * .3f; memcpy(hero, p, sizeof hero); memcpy(me_, p, sizeof me_); me_moves = hero_moves; steps_n++; if (!link_live()) own = 1; others(v, d);
    if (now != was || (!inside && land != wings_land() && d > 20)) {
        seed = getenv("HMBTN_SEED") ? (u32)atoi(getenv("HMBTN_SEED")) * 2654435761u | 1 : (seed ^ vblank_count * 2654435761u) | 1; for (i = 0; i < 8; i++) rnd();
        int new_day = was >= 0 && was / 64 == now / 64, there = link_live() ? his.here : 0, led = him_here && !(new_day && link_role == 1); if (him_here && !led) lead(); if (led) { own = 0; if (turn_ >= his.turn) turn_ = his.turn ? his.turn - 1 : 0; } else if (link_live() && !him_here) lead();
        if (!getenv("HMBTN_CATFOOD")) { if (new_day || there != 1) eaten(&tie.food); if ((new_day || there != 2) && at_home && trust() == 2) eaten(&tie.inner); }        /* while he was away; tests: it lies there still */
        was = now; land = wings_land(); ncat = 0; way_at = 0; d = 1; if (pal.on) pals_end(among(15, 40)); cat_at = inside + 1;
        if (led) his_new = 1; else if (inside) { if (at_home && trust() == 2 && !elsewhere()) appear(SLEEPS); else comes_in = among(1, 2.2f); }
        else { if (wants_in() && !getenv("HMBTN_CATAT")) at_home = 1; else if (at_home && !elsewhere()) { at_home = 0; by_door = 1; } if (!at_home) for (i = 0; i < want && i < MOST; i++) settle(i); by_door = 0; } }
    if (d > 120) d = 1;
    if (test_save && vblank_count > (u32)atoi(getenv("HMBTN_CATKEEP"))) { cat_saved(test_save, test_len); free(test_save); test_save = 0; }
    if (link_live()) {       /* two games, one cat */
        if (link_role == 2 && ncat && !held && elsewhere()) { ncat = 0; pals_end(20); say("she is with the other one"); }       /* both came at the same moment, each with her */
        if ((!own && !him_here) || (!own && !his_lead() && link_role == 1) || (!own && his_froze > 60 && !his.held)) lead();
        if (!own) { adopt(); goto told; }
        if (!inside && !ncat && !at_home && !elsewhere() && vblank_count % 32 < d) { settle(0); by_door = 0; }
    }
    if (inside) at_his_house(d); else if (at_home && !elsewhere() && !wants_in() && !in_sight(OUTX + 320, OUTZ - 100)) { at_home = 0; by_door = 1; settle(0); by_door = 0; }      /* morning, and he has been out all night */
    for (; d; d--) for (i = held; i < ncat; i++) { cat_t *c = &cat[i]; if (him_here) { int h = hypotf(c->p[0] - him[0], c->p[2] - him[2]) < hypotf(c->p[0] - me_[0], c->p[2] - me_[2]); memcpy(hero, h ? him : me_, sizeof hero); hero_moves = h ? him_moves : me_moves; } if (inside) { live_home(c); c->p[1] = ground(c->p[0], c->p[2]); } else live(c); c->face += turn_to(c->face, c->dir * PI / 2) * .14f; c->run += ((c->state == WALKS ? 1 : 0) - c->run) * .15f; }
    memcpy(hero, me_, sizeof hero); hero_moves = me_moves;
told:
    if (getenv("HMBTN_CATLOG") && (vblank_count % 4 < 2 || getenv("HMBTN_DRAWALL"))) for (i = 0; i < ncat; i++) rt_log("cat %d %u: does %d dir %d pic %d at %.0f %.0f %.0f, he %.0f away, others %d, the nearest %.0f away%s, eye %.0f %.0f %.0f, up %.0f dog %d %d does %d faces %d\n", i, vblank_count, cat[i].state, cat[i].dir, cat[i].pic, cat[i].p[0], cat[i].p[1], cat[i].p[2], hypotf(cat[i].p[0] - hero[0], cat[i].p[2] - hero[2]), nother, nother ? ({ float b = 1e9f; int k; for (k = 0; k < nother; k++) b = fminf(b, hypotf(cat[i].p[0] - other[k].p[0], cat[i].p[2] - other[k].p[1])); b; }) : 9999, held ? ", held" : "", eye.t[0], eye.t[1], eye.t[2], cat[i].up, (s32)RD32(DOG_AT), (s32)RD32(DOG_AT + 8), RD16(DOG_POSE), RD16(DOG_FACES));
    return ncat + has_bed + has_dish;
}

/* ------------------------------------------------------------ he and she: the button */
enum { NOTHING, STROKES, FILLS }; static int doing, gives; static u32 heart;
void o11_800c70cc(void); void o11_800cb4e0(void); void o11_800cb540(void); void o11_800d666c(void); void f_8001fabc(void);
void o11_800c8d24_orig(void); void o11_800c580c_orig(void); void o11_800c401c_orig(void); void o11_800cf044_orig(void); void o11_80107e2c_orig(void);
static void pose_him(int mode, int picture, int ticks) { A0 = PLAYER; A1 = (u32)mode; A2 = (u32)picture; A3 = (u32)ticks; o11_800c70cc(); }
static void out_of_hand(void) { u32 id = RD16(INHAND); if (id) { A0 = id; o11_800d666c(); } WR16(INHAND, 0); WR16(INHAND + 2, 0); WR16(INHAND + 4, 0); WR32(FLAGS, RD32(FLAGS) & ~(F_SHOWS | F_BIG | F_ITEM | 4)); }
static int food(int id) {
    static const u16 LIKES[] = { 0xA1, 0xA2, 0xA3, 0xD6, 0xD7, 0xD1, 0xD2, 0x8B, 0x8C, 0x8D, 0xAA, 0xC7, 0xE3, 0x8E, 0x8F, 0x90, 0xE4, 0x86, 0x87, 0xC4, 0xC5, 0xC6, 0xE8, 0x122, 0x123, 0x124, 0x125, 0x120, 0x11D };
    int i; for (i = 0; i < (int)(sizeof LIKES / sizeof *LIKES); i++) if (LIKES[i] == id) return 1; return 0;
}
static float ahead(float x, float z, float *dist) { int f = RD16(FACING) & 3; static const float to[4][2] = { { 0, -1 }, { -1, 0 }, { 0, 1 }, { 1, 0 } }; float dx = x - hero[0], dz = z - hero[2]; *dist = hypotf(dx, dz) + 1e-3f; return (dx * to[f][0] + dz * to[f][1]) / *dist; }
static int button(void) {
    u32 fl = RD32(FLAGS); float d, a; int id = RD16(INHAND), i; if (getenv("HMBTN_CATLOG")) rt_log("cat: button at %u: faces %d, flags %x, in hand %x, bowl %.0f away\n", vblank_count, RD16(FACING), fl, id, hypotf(hero[0] - BOWLX, hero[2] - BOWLZ)); if (!cat_ready() || held || fl & (1u << 8 | F_SCENE)) return 0;
    for (i = 0; i < 3; i++) me_[i] = hero[i] = (float)(s32)RD32(HERO + i * 4);
    furniture(); inside = !yard(); if (has_dish && fl & F_ITEM && food(id)) {
        a = ahead(BOWLX, BOWLZ, &d); if (FOOD || d > 380 || (d > 150 && a < .35f)) return 0;
        doing = FILLS; gives = id; out_of_hand(); pose_him(0x14, (RD16(FACING) & 3) + 0x0B, -2); return 1;
    }
    if (!ncat || fl & (F_ITEM | F_BIG) || id || !trust() || HE_HOLDS) return 0;
    a = ahead(cat[0].p[0], cat[0].p[2], &d); if (cat[0].up > 0 || cat[0].shown < 1 || d > (inside ? 300 : 360) || (d > 100 && a < (inside ? .6f : .45f))) return 0;
    if (!inside && trust() == 2 && tie.stroked_on == today()) {        /* the game lifts her as it lifts the dog */
        u32 sp = SP; SP -= 48; WR16(SP + 32, CATTHING); WR16(SP + 34, 0); WR16(SP + 36, 1); A0 = SP + 32; o11_800cb540(); SP = sp; lead(); held = 1; cat[0].comes = 0; if (rnd() < .4f) sounds(0, cat[0].p, .5f); say("he lifts her"); return 1;
    }
    lead(); doing = STROKES; cat[0].state = STROKED; cat[0].act = 2.6f; cat[0].beat = 0; cat[0].hurry = 0; if (cat[0].nap <= 0) cat[0].dir = toward(&cat[0], hero[0], hero[2]); heart = vblank_count; WR16(CUE, 0x25); WR16(CUE + 2, 0x55); sounds(1, cat[0].p, .5f);
    if (tie.stroked_on != today()) { tie.stroked_on = today(); tie.strokes++; } say("he strokes her"); pose_him(0x14, (RD16(FACING) & 3) + 0x43, 130); return 1;
}
OVL_HOOK(11, 800c8d24, player_handle_pickup) { if (A1 & CROSS && port_cat) { u32 a0 = A0, a1 = A1; if (button()) { V0 = 1; return; } A0 = a0; A1 = a1; } o11_800c8d24_orig(); }
OVL_HOOK(11, 800c580c, player_run_action) {
    if (doing && RD16(MODE) == 0x14) {
        if (doing == FILLS) { FOOD = gives; { u32 r = RA; RA = 0x800C580Cu; A0 = 7; f_8001fabc(); RA = r; } way_at = 0; say("he fills the bowl"); }
        doing = NOTHING; o11_800cb4e0(); V0 = 0; return;
    }
    doing = NOTHING; o11_800c580c_orig();
}
static void put_down(float x, float z) {        /* there, or as near to it as she can stand */
    int i, k; held = 0; if (!ncat) { by_door = 1; return; }
    for (i = 0; i < 9; i++) for (k = 0; k < 16; k++) { float a = k * PI / 8, u = x + cosf(a) * i * 60, w = z + sinf(a) * i * 60; if (open_ground(u, w, ground(u, w)) && fabsf(ground(u, w) - hero[1]) < 120 && near_man(u, w) > 130 && hypotf(u - OUTX, w - OUTZ) > 90) { cat[0].p[0] = u; cat[0].p[2] = w; cat[0].p[1] = ground(u, w); i = 99; break; } }
    cat[0].state = SITS; cat[0].act = among(3, 6); cat[0].still = 12; cat[0].hurry = 0; cat[0].up = 0; cat[0].dir = toward(&cat[0], hero[0], hero[2]); cat[0].face = cat[0].dir * PI / 2; say("he puts her down");
}
OVL_HOOK(11, 800cf044, farm_place_held) { if ((u16)A0 == CATTHING && held) { put_down((float)(s32)RD32(A2), (float)(s32)RD32(A2 + 8)); return; } o11_800cf044_orig(); }
OVL_HOOK(11, 800c401c, player_frame_update) {
    int id = RD16(INHAND); if (house() >= 0) learn_floor(); catshop_test(); if (drop_it) { drop_it = 0; if (held) { if (id == CATTHING) { out_of_hand(); o11_800cb4e0(); id = 0; } held = 0; } }        /* both reached for her at once, the other one has her */
    if (held && id == CATTHING && RD32(FLAGS) & 8 && yard()) { out_of_hand(); o11_800cb4e0(); put_down(hero[0] + 150, hero[2] + 60); by_door = 1; id = 0; }        /* he goes through a door: she stays outside and waits */
    if ((id == CATTHING || held) && !(RD32(FLAGS) & F_SCENE) && (!yard() || !port_cat) && (RD16(AREA_PLACE) != 1 || !port_cat)) { if (id == CATTHING) { out_of_hand(); o11_800cb4e0(); } held = 0; by_door = 1; say("she stays on the farm"); }      /* she does not come along */
    else if (held && id != CATTHING && RD16(MODE) != 0x0E) put_down(hero[0], hero[2]);
    share_touch(0); o11_800c401c_orig(); share_touch(1); coop_bath();
}
OVL_HOOK(11, 80107e2c, cue_draw_frame) {        /* the heart is hers */
    int his_ = A0 == HIS_CUE; const float *who = his_ ? him : hero;
    if ((his_ ? him_here && his.heart : A0 == CUE && heart && vblank_count - heart < 150) && ncat) {
        const float at[2][3] = { { who[0] + 150, who[1] - 100, who[2] - 150 }, { cat[0].p[0], cat[0].p[1], cat[0].p[2] } }; float q[2][2]; int k; const view_t *v = &eye;        /* from the point at his hand, where the game has it, to her */
        for (k = 0; k < 2; k++) { const float *p = at[k]; float z = fmaxf(v->m[6] * p[0] + v->m[7] * p[1] + v->m[8] * p[2] + v->t[2], v->h * .5f); q[k][0] = (v->m[0] * p[0] + v->m[1] * p[1] + v->m[2] * p[2] + v->t[0]) * v->h / z; q[k][1] = (v->m[3] * p[0] + v->m[4] * p[1] + v->m[5] * p[2] + v->t[1]) * v->h / z; }
        A2 = (u32)(s32)((s16)A2 + q[1][0] - q[0][0]); A3 = (u32)(s32)((s16)A3 + 40 + q[1][1] - q[0][1] - 34);
    }
    o11_80107e2c_orig();
}

/* in his arms: there where the game shows its own picture of her */
static struct { float x, y, away; } arms; static int in_arms;
void cat_begin(void) { in_arms = 0; }
int cat_held(const glr_vtx_t *v, const glr_prim_t *p) {
    float f[2]; int second; if (!port_cat || !gpu_gl || !IN_HAND || (HE_HOLDS && p->tpy < 512) || !yard() || hand_code(v, p, &second, f) != CATTHING) return 0;
    if (!in_arms) { in_arms = 1; arms.x = f[0]; arms.y = f[1]; arms.away = glr_list_index * 16.0f + 8.0f; if (getenv("HMBTN_CATLOG")) { float h[3]; int k; for (k = 0; k < 3; k++) h[k] = (float)(s32)RD32(HERO + k * 4); rt_log("cat arms at %u: away %.0f, he %.0f\n", vblank_count, arms.away, eye.m[6] * h[0] + eye.m[7] * h[1] + eye.m[8] * h[2] + eye.t[2]); } } return 1;
}
static int carried(const view_t *v, cat_t *c, float *near_) {
    float q, s[3]; int j; static const int way[4] = { 3, 2, 1, 0 }; if (!in_arms) return 0; *c = cat[0]; q = fmaxf(arms.away, 200) / v->h; s[0] = (arms.x + glr_margin - v->ox) * q - v->t[0]; s[1] = (arms.y + 2 - v->oy) * q - v->t[1]; s[2] = v->h * q - v->t[2];
    for (j = 0; j < 3; j++) c->p[j] = v->back[j] * s[0] + v->back[3 + j] * s[1] + v->back[6 + j] * s[2];
    c->dir = way[(HE_HOLDS ? his_faces : RD16(FACING)) & 3]; c->face = c->dir * PI / 2; c->pic = 14; c->run = 0; *near_ = arms.away + (c->dir == 1 || c->dir == 2 ? 10 : -6); return 1;        /* he turns his back to us: then she is behind him */
}

void o11_801090a4_orig(void);
OVL_HOOK(11, 801090a4, dog_update_phase) { if (share_led(33)) { V0 = 0; return; } if (!pals_drive_the_dog()) o11_801090a4_orig(); }
/* ------------------------------------------------------------ painting her */
static GLuint prog, dprog, tex, vao; static float card[3], cside[2];
static const char *VS =
"#version 450 core\n"
"uniform mat3 u_r; uniform vec3 u_t, u_p, u_floor; uniform vec4 u_cell; uniform float u_near;\n"        /* u_cell: the picture in the sheet, where it stands in it */
SUN_GLSL
"out vec2 f_uv; flat out vec3 f_light;\n"
"void main() {\n"
"  vec2 c = vec2(gl_VertexID & 1, gl_VertexID >> 1); vec3 v = u_r * u_floor + u_t; vec2 s = u_p.xy + v.xy * u_p.z / v.z + c * 32.0 - u_cell.zw;\n"
"  gl_Position = vec4((s / vec2(512.0, 256.0) - 1.0) * v.z, 4.0 * v.z / (u_near > 0.0 ? u_near : v.z - 60.0), v.z); f_uv = u_cell.xy + c * 32.0;\n"
"  float open = 1.0 - (u_sunk.x > 0.5 ? max(sun_shadow(u_floor - vec3(0.0, 70.0, 0.0), vec3(0.0), 0.0, 5), 0.0) : 0.0); f_light = u_sunk.x > 0.5 ? mix(u_dark, u_lit, open) : vec3(1.0);\n"
"}\n";
static const char *FS =
"#version 450 core\n"
"in vec2 f_uv; flat in vec3 f_light; out vec4 o; layout(binding=0) uniform sampler2D u_sheet;\n"
"uniform float u_shown; void main() { vec4 c = texelFetch(u_sheet, ivec2(floor(f_uv)), 0); if (c.a < 0.5) discard; o = vec4(min(c.rgb * f_light, vec3(1.0)), u_shown); }\n";
static const char *DVS =
"#version 450 core\n"
"uniform vec4 u_sunm[3]; uniform vec3 u_floor; uniform vec4 u_cell, u_card; out vec2 f_uv;\n"        /* u_card: its right, how wide and how high a dot is */
"void main() { vec2 c = vec2(gl_VertexID & 1, gl_VertexID >> 1), q = c * 32.0 - u_cell.zw; vec4 w = vec4(u_floor + vec3(u_card.x * q.x * u_card.z, q.y * u_card.w, u_card.y * q.x * u_card.z), 1.0); f_uv = u_cell.xy + c * 32.0; gl_Position = vec4(dot(u_sunm[0], w), dot(u_sunm[1], w), dot(u_sunm[2], w), 1.0); }\n";
static const char *DFS = "#version 450 core\nin vec2 f_uv; layout(binding=0) uniform sampler2D u_sheet; void main() { if (texelFetch(u_sheet, ivec2(floor(f_uv)), 0).a < 0.5) discard; }\n";
/* the bowl: turned on a wheel; what lies in it is a little heap */
static GLuint bprog, bdprog;
#define BOWL_GLSL \
"const vec2 SIDE[10] = vec2[10](vec2(0.62, 0.0), vec2(0.72, 0.03), vec2(0.90, 0.26), vec2(1.0, 0.50), vec2(0.985, 0.56), vec2(0.93, 0.54), vec2(0.80, 0.30), vec2(0.60, 0.16), vec2(0.30, 0.12), vec2(0.0, 0.12));\n" \
"const vec2 HEAP[10] = vec2[10](vec2(0.94, 0.40), vec2(0.92, 0.42), vec2(0.84, 0.47), vec2(0.72, 0.53), vec2(0.58, 0.58), vec2(0.44, 0.62), vec2(0.30, 0.645), vec2(0.16, 0.66), vec2(0.06, 0.665), vec2(0.0, 0.665));\n" \
"uniform vec3 u_floor; uniform vec4 u_heap; const float R = 56.0;\n"      /* u_heap: 1 what lies in it, how much, how flat, its kind */ \
"vec3 turned(int i, out vec3 n, out vec3 own) { int e = i / 6, c = i % 6, r = e / 9, k = e % 9; bool a = c == 1 || c == 2 || c == 4, b = c == 2 || c == 4 || c == 5; int s = r + (a ? 1 : 0), t = k + (b ? 1 : 0); float an = float(s) * 6.2831853 / 28.0; vec2 q = u_heap.x > 0.5 ? HEAP[t] : SIDE[t], p0 = u_heap.x > 0.5 ? HEAP[max(t - 1, 0)] : SIDE[max(t - 1, 0)], p1 = u_heap.x > 0.5 ? HEAP[min(t + 1, 9)] : SIDE[min(t + 1, 9)], d = p1 - p0;\n" \
"  if (u_heap.x > 0.5) { float lump = u_heap.z > 0.5 ? 0.0 : 0.045 * sin(an * 5.0 + q.x * 9.0) * sin(q.x * 14.0 + an * 2.0) * step(0.05, q.x); q.y = mix(0.20, mix(q.y, 0.44, u_heap.z), u_heap.y) + lump; if (u_heap.z > 0.5) d = vec2(-1.0, 0.0); }\n" \
"  vec2 m = normalize(vec2(d.y, -d.x)); n = vec3(cos(an) * m.x, m.y, sin(an) * m.x); own = vec3(q.x, q.y, an); return u_floor + vec3(cos(an) * q.x, -q.y, sin(an) * q.x) * R; }\n"
static const char *BVS =
"#version 450 core\n"
"uniform mat3 u_r; uniform vec3 u_t, u_p;\n" BOWL_GLSL SUN_GLSL
"out vec3 f_n, f_own; flat out vec3 f_light; flat out float f_open;\n"
"void main() { vec3 w = turned(gl_VertexID, f_n, f_own), v = u_r * w + u_t; gl_Position = vec4((u_p.xy * v.z + v.xy * u_p.z) / vec2(512.0, 256.0) - v.z, 4.0, v.z);\n"
"  f_open = 1.0 - (u_sunk.x > 0.5 ? max(sun_shadow(u_floor - vec3(0.0, 60.0, 0.0), vec3(0.0), 0.0, 5), 0.0) : 0.0); f_light = u_sunk.x > 0.5 ? mix(u_dark, u_lit, f_open) : vec3(1.0); }\n";
static const char *BFS =
"#version 450 core\n"
"in vec3 f_n, f_own; flat in vec3 f_light; flat in float f_open; out vec4 o; uniform vec4 u_heap; uniform vec3 u_sunny, u_eye;\n"
"float h2(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }\n"
"void main() { vec3 n = normalize(vec3(f_n.x, -f_n.y, f_n.z)), c; if (dot(n, u_eye) > 0.0) n = -n;\n"
"  if (u_heap.x > 0.5) { vec2 p = vec2(cos(f_own.z), sin(f_own.z)) * f_own.x; float g = h2(floor(p * 5.0 + 0.5 * sin(p.yx * 7.0))); int k = int(u_heap.w + 0.5); c = k == 0 ? mix(vec3(0.74, 0.70, 0.68), vec3(0.93, 0.66, 0.56), g) : k == 1 ? vec3(0.98, 0.97, 0.93) : k == 2 ? mix(vec3(0.98, 0.80, 0.30), vec3(0.99, 0.90, 0.58), g) : k == 3 ? mix(vec3(0.98, 0.74, 0.20), vec3(0.99, 0.96, 0.88), step(0.45, g)) : mix(vec3(0.52, 0.28, 0.18), vec3(0.72, 0.42, 0.28), g); }\n"
"  else { bool inner = f_own.x < 0.93 && f_own.y > 0.11 && f_n.y > -0.2; c = inner ? vec3(0.93, 0.93, 0.90) : vec3(0.30, 0.50, 0.74); if (!inner && f_own.y > 0.43) c = vec3(0.95, 0.94, 0.90); if (inner) c *= 0.72 + 0.5 * f_own.y; }\n"
"  float d = dot(n, normalize(u_sunny)), form = 0.66 + 0.20 * (0.5 - 0.5 * n.y) + 0.32 * max(d, 0.0) * mix(0.35, 1.0, f_open), shine = pow(max(dot(n, normalize(normalize(u_sunny) - u_eye)), 0.0), 40.0) * (u_heap.x > 0.5 ? 0.12 : 0.40) * mix(0.3, 1.0, f_open);\n"
"  o = vec4(min(c * f_light * form + shine * f_light, vec3(1.0)), 0.0); }\n";
static const char *BDVS = "#version 450 core\nuniform vec4 u_sunm[3];\n" BOWL_GLSL "void main() { vec3 n, own; vec4 w = vec4(turned(gl_VertexID, n, own), 1.0); gl_Position = vec4(dot(u_sunm[0], w), dot(u_sunm[1], w), dot(u_sunm[2], w), 1.0); }\n";
static const char *BDFS = "#version 450 core\nvoid main() {}\n";
#include "catbed.h"
static int init(void) {
    static int done; int coat, dir, pic, x, y; u32 *px; const int W = CAT_PICS * CAT_DOTS, H = 16 * CAT_DOTS; const char *s = cat_dots; if (done) return done > 0; done = -1;
    prog = glr_program(VS, FS, "the cat"); dprog = glr_program(DVS, DFS, "the cat and the sun"); bprog = glr_program(BVS, BFS, "the cat's bowl"); bdprog = glr_program(BDVS, BDFS, "the cat's bowl and the sun"); kprog = glr_program(KVS, KFS, "her basket"); if (!prog || !dprog || !bprog || !bdprog || !kprog) return 0;
    px = calloc((size_t)W * H, 4); if (!px) return 0;
    for (coat = 0; coat < 4; coat++) for (dir = 0; dir < 4; dir++) for (pic = 0; pic < CAT_PICS; pic++) for (y = 0; y < CAT_DOTS; y++) for (x = 0; x < CAT_DOTS; x++) { int i = *s++ - 'a'; u32 c = cat_colours[coat][i]; if (i) px[((coat * 4 + dir) * CAT_DOTS + y) * W + pic * CAT_DOTS + x] = 0xFF000000u | (c >> 16 & 255) | (c & 0xFF00) | (c & 255) << 16; }
    gl.GenTextures(1, &tex); gl.BindTexture(GL_TEXTURE_2D, tex); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, W, H); gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    free(px); gl.GenVertexArrays(1, &vao); done = 1; return 1;
}
static int coat_of(const cat_t *c) { return c->coat < 0 ? port_catcoat & 3 : c->coat; }
static void one(GLuint p, const cat_t *c, const float *floor_) {
    gl.Uniform3f(gl.GetUniformLocation(p, "u_floor"), floor_[0], floor_[1], floor_[2]); gl.Uniform4f(gl.GetUniformLocation(p, "u_cell"), (float)(c->pic * CAT_DOTS), (float)((coat_of(c) * 4 + c->dir) * CAT_DOTS), CAT_FOOT_X, CAT_FOOT_Y); gl.DrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}
static void bowl(GLuint p) {
    int f = FOOD, kind = f >= 0x8B && f <= 0x8D ? 1 : f == 0xAA || f == 0xC7 || f == 0xE3 ? 1 : (f >= 0x8E && f <= 0x90) || f == 0xE4 ? 2 : f == 0x86 || f == 0x87 || (f >= 0xC4 && f <= 0xC6) || f == 0xE8 || (f >= 0x122 && f <= 0x125) ? 3 : f == 0x120 ? 4 : 0; float left = ncat && cat[0].state == EATS ? fminf(fmaxf(cat[0].act / 9, 0), 1) : 1;
    gl.Uniform3f(gl.GetUniformLocation(p, "u_floor"), BOWLX, ground(BOWLX, BOWLZ), BOWLZ); gl.Uniform4f(gl.GetUniformLocation(p, "u_heap"), 0, 0, 0, 0); gl.DrawArrays(GL_TRIANGLES, 0, 28 * 9 * 6);
    if (f) { gl.Uniform4f(gl.GetUniformLocation(p, "u_heap"), 1, left, kind == 1, (float)kind); gl.DrawArrays(GL_TRIANGLES, 0, 28 * 9 * 6); }
}
void cat_sunpass(const float *m) {
    int i; cat_t a; float near_, l = fmaxf(hypotf(sun_dir[0], sun_dir[2]), 1e-3f); if (!init()) return;
    gl.BindVertexArray(vao); gl.UseProgram(bdprog); gl.Uniform4fv(gl.GetUniformLocation(bdprog, "u_sunm"), 3, m); bowl(bdprog); if (port_catshape && !in_arms) return;
    cside[0] = sun_dir[2] / l; cside[1] = -sun_dir[0] / l; if (cside[0] * card[0] + cside[1] * card[1] < 0) { cside[0] = -cside[0]; cside[1] = -cside[1]; }
    gl.UseProgram(dprog); gl.Uniform4fv(gl.GetUniformLocation(dprog, "u_sunm"), 3, m); gl.Uniform4f(gl.GetUniformLocation(dprog, "u_card"), cside[0], cside[1], 7.6f, 8.4f); gl.ActiveTexture(GL_TEXTURE0); gl.BindTexture(GL_TEXTURE_2D, tex);
    for (i = IN_HAND; i < ncat; i++) { a = cat[i]; a.p[1] -= a.up; one(dprog, &a, a.p); }
    if (IN_HAND && carried(&eye, &a, &near_)) one(dprog, &a, a.p);
}
/* in a room: what the lamps, the windows and the fire see of her - her picture turned towards the light - and where she stands */
int cat_cards(const view_t *v, const float *at, wall_t *out, int most) {
    const cat_t *c = &cat[0]; const char *s; float side[2], l; int x, y, n = 0; if (!cat_inside() || !ncat || c->shown < .5f || (at && hypotf(at[0] - c->p[0], at[2] - c->p[2]) < 60)) return 0;
    side[0] = at ? c->p[2] - at[2] : sun_dir[2]; side[1] = at ? at[0] - c->p[0] : -sun_dir[0]; l = fmaxf(hypotf(side[0], side[1]), 1e-3f); side[0] /= l; side[1] /= l; if (side[0] * v->m[0] + side[1] * v->m[2] < 0) { side[0] = -side[0]; side[1] = -side[1]; }
    s = cat_dots + (((c->coat < 0 ? port_catcoat & 3 : c->coat) * 4 + c->dir) * CAT_PICS + c->pic) * CAT_DOTS * CAT_DOTS;
    for (y = 0; y < CAT_DOTS; y++) for (x = 0; x < CAT_DOTS; x++) {
        int a = x, k; if (s[y * CAT_DOTS + x] == 'a') continue; while (x < CAT_DOTS && s[y * CAT_DOTS + x] != 'a') x++; if (n + 6 > most) return n;
        for (k = 0; k < 6; k++) { static const u8 U[6] = { 0, 1, 0, 1, 1, 0 }, V[6] = { 0, 0, 1, 0, 1, 1 }; float u = ((U[k] ? x : a) - CAT_FOOT_X) * 7.6f, w = (y + V[k] - CAT_FOOT_Y) * 8.4f; out[n++] = (wall_t){ c->p[0] + side[0] * u, c->p[1] + w, c->p[2] + side[1] * u, 0, 0, 0xFFFFFFFFu }; }
    }
    return n;
}
int cat_foot(float (*f)[4], int most) {
    int n = 0; if (!cat_inside()) return 0; if (ncat && cat[0].shown >= .5f && n < most) { memcpy(f[n], cat[0].p, 12); f[n++][3] = 75; }
    if (has_bed && n < most) { f[n][0] = bed_[0]; f[n][1] = 0; f[n][2] = bed_[1]; f[n++][3] = 152; } if (has_dish && n < most) { f[n][0] = dish_[0]; f[n][1] = 0; f[n][2] = dish_[1]; f[n++][3] = 62; } return n;
}
int cat_things(wall_t *out, int most) {         /* what a light sees of the basket and the bowl: a ring each */
    int k, i, j, n = 0; if (!cat_inside()) return 0;
    for (k = 0; k < 2; k++) if (k ? has_dish : has_bed) for (i = 0; i < 16 && n + 6 <= most; i++) for (j = 0; j < 6; j++) {
        static const u8 U[6] = { 0, 1, 0, 1, 1, 0 }, V[6] = { 0, 0, 1, 0, 1, 1 }; const float *p = k ? dish_ : bed_; float a = (i + U[j]) * PI / 8, x = cosf(a), z = sinf(a), low = fmaxf(0, fminf(1, (-(x * eye.m[6] + z * eye.m[8]) / fmaxf(hypotf(eye.m[6], eye.m[8]), 1e-3f) - .35f) / .57f)), r = k ? 50 : 121, h = k ? 26 : 55 - 25 * low;
        out[n++] = (wall_t){ p[0] + x * r, V[j] ? -h : 0, p[1] + z * r, 0, 0, 0xFFFFFFFFu }; }
    return n;
}
static void round_one(const view_t *v, int sunny, const cat_t *c, float near_, int in_arms_) {
    static const float LOOK[CAT_PICS] = { [7] = -.62f, [8] = .62f }; static float look, eat, joy; puss_t p; memset(&p, 0, sizeof p); memcpy(p.p, c->p, 12); p.face = c->face; p.run = c->run; p.beat = c->beat; look += (LOOK[c->pic] - look) * .1f; eat += ((c->pic == 9 || c->pic == 10) - eat) * .12f; joy += ((c->pic == 11 || c->pic == 12) - joy) * .12f;
    p.look = look; p.eat = eat; p.joy = joy; p.held = in_arms_; p.near_ = near_; p.coat = coat_of(c);
    { static float w[6]; const float to[6] = { c->pic == 15 || c->pic == 16, c->pic == 19 || c->pic == 24, c->pic == 24, c->pic == 20 || c->pic == 21, c->pic == 20 ? 1.0f : -1.0f, c->pic == 22 || c->pic == 23 }; int i; for (i = 0; i < 6; i++) w[i] += (to[i] - w[i]) * .2f; p.low = w[0]; p.bow = w[1]; p.reach = w[2]; p.rear = c->pic == 20 || c->pic == 21 ? w[3] : 0; p.paw = w[4]; p.wash = w[5]; p.up = c->up; if (c->up > 0) p.air = c->pic == 17 ? .45f : -.30f; if (p.air) p.low = p.bow = 0; { static float nap; const int lies = c->pic >= 26; nap += (lies - nap) * .06f; if (c->act > 1e8f) nap = 1; p.nap = nap; } } critters_puss(v, sunny, &p);
}
/* the game draws those who walk about as if they stood 235 nearer: when she is before one of them, she has to be nearer still. 0: nothing to do */
static float away_of(const view_t *v, float x, float y, float z) { return v->m[6] * x + v->m[7] * y + v->m[8] * z + v->t[2]; }
static float in_front(const view_t *v, const cat_t *c) {
    float mine = away_of(v, c->p[0], c->p[1], c->p[2]), best = 0; int i; if (inside) return 0;
    for (i = him_here ? -3 : -2; i < nother; i++) { const float *p = i == -3 ? him : i == -2 ? hero : other[i < 0 ? 0 : i].p, x = i == -1 ? (float)(s32)RD32(DOG_AT) : p[0], z = i == -1 ? (float)(s32)RD32(DOG_AT + 8) : i <= -2 ? p[2] : p[1]; float d; if (i == -1 && !pal.drives) continue;
        if (fabsf((x - c->p[0]) * v->m[0] + (z - c->p[2]) * v->m[2]) > 230 || hypotf(x - c->p[0], z - c->p[2]) > 420) continue; d = away_of(v, x, c->p[1], z); if (mine < d - 8 && mine - 60 > d - 270 && (!best || d - 270 < best)) best = d - 270; }
    return best > v->h * .5f ? best : 0;
}
static int before(const view_t *v, const float *p) { return v->m[6] * p[0] + v->m[8] * p[1] + v->t[2] > v->h * .5f; }
static void furnish(const view_t *v, const float *sun) {        /* her things in the house; the light of the room falls on them afterwards */
    int k; float l = fmaxf(hypotf(v->m[6], v->m[8]), 1e-3f);
    gl.Viewport(-v->x1 * v->s, -v->y1 * v->s, 1024 * v->s, 512 * v->s); gl.Disable(GL_BLEND); gl.DepthMask(1); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL); gl.BindVertexArray(vao);
    for (k = 0; k < 2; k++) if (k ? has_bed : has_dish) {
        const float *p = k ? bed_ : dish_; GLuint g = k ? kprog : bprog; if (!before(v, p)) continue; gl.UseProgram(g); gl.UniformMatrix3fv(gl.GetUniformLocation(g, "u_r"), 1, 1, v->m); gl.Uniform3f(gl.GetUniformLocation(g, "u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(gl.GetUniformLocation(g, "u_p"), v->ox, v->oy, v->h); gl.Uniform3f(gl.GetUniformLocation(g, "u_sunny"), sun[0], sun[1], sun[2]); gl.Uniform3f(gl.GetUniformLocation(g, "u_eye"), v->m[6], v->m[7], v->m[8]);
        if (k) { gl.Uniform3f(gl.GetUniformLocation(g, "u_floor"), p[0], 0, p[1]); gl.Uniform2f(gl.GetUniformLocation(g, "u_front"), -v->m[6] / l, -v->m[8] / l); gl.DrawArrays(GL_TRIANGLES, 0, 40 * 15 * 6); } else { gl.Uniform4f(gl.GetUniformLocation(g, "u_sunk"), 0, 1, 1, 1); bowl(g); }
    }
}
void cat_draw(const view_t *v, int sunny) {
    static const float still[3] = { -.60f, -.75f, -.28f }; const float *sun = sunny ? sun_dir : still; float who[MOST + 1][8], near_ = 0; cat_t a; int i, n = 0, arm; card[0] = v->m[0]; card[1] = v->m[2]; if (!init()) return; arm = IN_HAND && carried(v, &a, &near_); if (inside) { furnish(v, still); goto her; }
    for (i = IN_HAND; i < ncat; i++) if (!sunny || port_catshape) { float *w = who[n++]; memcpy(w, cat[i].p, 12); w[1] -= 20; w[3] = cat[i].face; w[4] = 95; w[5] = 50; w[6] = w[7] = 1; }
    if (!sunny) { float *w = who[n++]; w[0] = BOWLX; w[1] = ground(BOWLX, BOWLZ) - 10; w[2] = BOWLZ; w[3] = 0; w[4] = w[5] = 52; w[6] = w[7] = 1; }
    if (n) wings_shadows(v, sunny, (const float (*)[8])who, n);
    if (wings_shade == 1) return;
    gl.Viewport(-v->x1 * v->s, -v->y1 * v->s, 1024 * v->s, 512 * v->s); gl.Disable(GL_BLEND); gl.DepthMask(1); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL); gl.BindVertexArray(vao);
    gl.UseProgram(bprog); gl.UniformMatrix3fv(gl.GetUniformLocation(bprog, "u_r"), 1, 1, v->m); gl.Uniform3f(gl.GetUniformLocation(bprog, "u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(gl.GetUniformLocation(bprog, "u_p"), v->ox, v->oy, v->h); gl.Uniform3f(gl.GetUniformLocation(bprog, "u_sunny"), sun[0], sun[1], sun[2]); gl.Uniform3f(gl.GetUniformLocation(bprog, "u_eye"), v->m[6], v->m[7], v->m[8]);
    if (sunny) sun_uniforms(bprog); else gl.Uniform4f(gl.GetUniformLocation(bprog, "u_sunk"), 0, 1, 1, 1);
    { float z = v->m[6] * BOWLX + v->m[8] * BOWLZ + v->t[2]; if (z > v->h * .5f) bowl(bprog); }
her:
    gl.Viewport(-v->x1 * v->s, -v->y1 * v->s, 1024 * v->s, 512 * v->s); gl.Disable(GL_BLEND); gl.DepthMask(1); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL); gl.BindVertexArray(vao);
    if (port_catshape) { for (i = IN_HAND; i < ncat; i++) round_one(v, sunny, &cat[i], in_front(v, &cat[i]), 0); if (arm) round_one(v, sunny, &a, near_, 1); return; }
    gl.UseProgram(prog); gl.UniformMatrix3fv(gl.GetUniformLocation(prog, "u_r"), 1, 1, v->m); gl.Uniform3f(gl.GetUniformLocation(prog, "u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(gl.GetUniformLocation(prog, "u_p"), v->ox, v->oy, v->h); gl.Uniform1f(gl.GetUniformLocation(prog, "u_near"), 0);
    if (sunny) sun_uniforms(prog); else gl.Uniform4f(gl.GetUniformLocation(prog, "u_sunk"), 0, 1, 1, 1);
    gl.ActiveTexture(GL_TEXTURE0); gl.BindTexture(GL_TEXTURE_2D, tex); gl.BindVertexArray(vao);
    for (i = IN_HAND; i < ncat; i++) {
        float z = v->m[6] * cat[i].p[0] + v->m[7] * cat[i].p[1] + v->m[8] * cat[i].p[2] + v->t[2]; if (z < v->h * .5f || cat[i].shown < .02f) continue; a = cat[i]; a.p[1] -= a.up;
        gl.Uniform1f(gl.GetUniformLocation(prog, "u_shown"), a.shown < 1 ? a.shown : 0); if (a.shown < 1) { gl.Enable(GL_BLEND); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE); } gl.Uniform1f(gl.GetUniformLocation(prog, "u_near"), in_front(v, &a)); one(prog, &a, a.p); gl.Uniform1f(gl.GetUniformLocation(prog, "u_near"), 0); gl.Disable(GL_BLEND); gl.Uniform1f(gl.GetUniformLocation(prog, "u_shown"), 0);
    }
    if (arm) { gl.Uniform1f(gl.GetUniformLocation(prog, "u_near"), near_); one(prog, &a, a.p); }
}
