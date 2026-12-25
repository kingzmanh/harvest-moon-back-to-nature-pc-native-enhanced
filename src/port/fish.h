/* fish.c: fish under the clear water: the ones let go in the pond, and a few in the river */
#pragma once
#include "tree.h"
enum { LEAP_CARP = 3, LEAP_CHAR, POND_ANGLER };        /* the ones he catches: two that only leap, one that only swims */
extern int port_fish;                       /* hmbtn.ini: 0 none, 1 the farm's river and pond */
int  fish_ready(void);
void fish_area(void);                       /* the water has moved to another place: they start anew */
int  fish_draw(const view_t *v, int w, int h, const float sun[3], GLuint tex[3]);       /* those in sight, for the water's shader: colour, depth, shadow on the bed; how many */
/* the ones that leap (jump.c) */
typedef struct { float p[3], f[3], u[3], size, phase, amp, bend; int kind; u32 seed; } leaper_t;       /* where it is, the way its nose and its back point */
void fish_air(const view_t *v, int sunny, const leaper_t *q, int n);
int  fish_pick(float r, float p[2], float *yaw, float *size, int *kind, u32 *seed);     /* one of the farm's, by lot (r: 0..1); -1: none */
int  fish_again(int i, float p[2], float *yaw, float *size, int *kind, u32 *seed);       /* the same one once more; 0: it cannot */
void fish_gone(int i);                      /* it is in the air now */
int  fish_many(void);                       /* how many could leap: a full pond counts no more than a dozen */
void fish_land(int i, float x, float z, float yaw);
int  fish_lamp(const view_t *v, float at[4]);          /* the angler in the pond: where one sees its lamp (dots), how far away, dots for a dot of its picture; 0: none */
void fish_rises(float rise[4][4]);          /* rings where one has touched the surface: x, z, seconds since, how strong (0 none) */
