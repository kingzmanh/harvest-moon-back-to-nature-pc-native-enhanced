/* mirror.c: two players in one area see the same small life there: birds, butterflies, gulls, wild animals, swallows,
 * fish, lightning, the snow that slides off the trees. The game of the one who came first leads; the other one's
 * goes on by itself in the same way and is put right a few times a second. */
#pragma once
#include "port.h"
#include <math.h>
#include "guard.h"
enum { MR_FLIES, MR_BIRDS, MR_GULLS, MR_CRITTERS, MR_SWALLOWS, MR_FISH, MR_WILD, MR_WIND, MR_LEAVES, MR_SEEDS, MR_FIREFLIES, MR_STATES, MR_LEAP = MR_STATES, MR_STRIKE, MR_SLIDE, MR_SNOW, MR_KINDS };
typedef struct { void *p; u32 n; } mirrored_t;
int  mirror(int kind, const mirrored_t *p, int n, u32 since);     /* first thing in a step. since: the blank up to which all this has gone on, one of the pieces too */
#define MIRROR(kind, since, ...) do { const mirrored_t p_[] = { __VA_ARGS__ }; mirror(kind, p_, (int)(sizeof p_ / sizeof *p_), since); } while (0)
#define PIECE(x) { &(x), sizeof (x) }
extern int mirror_new;              /* the last MIRROR has brought something: its numbers are to be looked at */
int  mirror_together(void);         /* he is in the area where I am */
int  mirror_led(void);              /* he is, and his game leads */
void mirror_tell(int kind, const void *p, u32 n);       /* something that has just begun here */
void mirror_hear(const u8 *p, u32 n);
void mirror_frame(void);
void storm_hear(const void *p, u32 n); void jump_hear(const void *p, u32 n); void shed_hear(const void *p, u32 n); void shed_hear_all(const void *p, u32 n);
/* the animals mind whoever of the two is nearer. For a file with hero[3] and hero_speed */
typedef struct { float p[3], speed; } man_t;
int  mirror_man(man_t *him);
#define MIRROR_MEN \
static man_t me__, he__; static int he_here__, both__; \
static void men_in(void) { memcpy(me__.p, hero, 12); me__.speed = hero_speed; he_here__ = mirror_man(&he__); both__ = 1; } \
static void near_to(float x, float z) { const man_t *m = he_here__ && hypotf(x - he__.p[0], z - he__.p[2]) < hypotf(x - me__.p[0], z - me__.p[2]) ? &he__ : &me__; memcpy(hero, m->p, 12); hero_speed = m->speed; } \
static int he_sees(float x, float z) { return both__ && he_here__ && hypotf(x - he__.p[0], z - he__.p[2]) < 1700; } \
static void men_out(void) { memcpy(hero, me__.p, 12); hero_speed = me__.speed; both__ = 0; }
/* the same for the light things that a man stirs up as he walks. For a file with DT: hero and walk are those of the man in question, men__[0] is me */
#define MIRROR_WALKERS \
static float men__[2][3], pace__[2][3]; static int who__, two__; \
static void walkers(const float *at, u32 d) { man_t h; int m, k; two__ = mirror_man(&h); for (m = 0; m < 2; m++) for (k = 0; k < 3; k++) { const float *p = m ? h.p : at; float s; if (m && !two__) { pace__[1][k] = 0; continue; } s = (p[k] - men__[m][k]) / (d * DT); men__[m][k] = p[k]; pace__[m][k] = fabsf(s) > 1500 ? 0 : pace__[m][k] * 0.5f + s * 0.5f; } } \
static void nearest_to(float x, float z) { who__ = two__ && hypotf(x - men__[1][0], z - men__[1][2]) < hypotf(x - men__[0][0], z - men__[0][2]); } \
static int near_any(float x, float z, float far_) { return (fabsf(x - men__[0][0]) < far_ && fabsf(z - men__[0][2]) < far_) || (two__ && fabsf(x - men__[1][0]) < far_ && fabsf(z - men__[1][2]) < far_); }
/* tests, HMBTN_MOVELOG=1: where each one is, blank for blank */
int mirror_tracing(void);
#define TRACE(c, list, n, st) do { if (mirror_tracing()) for (int i_ = 0; i_ < (n); i_++) if (list[i_].st) rt_log("move %c%d %u %.1f %.1f %.1f %d\n", c, i_, vblank_count, list[i_].p[0], list[i_].p[1], list[i_].p[2], (int)list[i_].st); } while (0)
