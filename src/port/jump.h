/* jump.c: now and then a fish leaps out of the river, the pond, the lake or the sea */
#pragma once
#include "tree.h"
extern int port_jump;                       /* hmbtn.ini: 0 they stay under water */
int  jump_ready(void);
void jump_step(const view_t *v);            /* once for every picture */
void jump_draw(const view_t *v, int sunny); /* the fish, before the water: so it is mirrored, and the water closes over it */
void jump_over(const view_t *v, int sunny); /* the splash, after the water */
void jump_rises(float r[4][4]);             /* their rings, before weaker ones */
int  jump_hit(float x, float y, float z, float big, int in);        /* the line, or what he throws, hits the water (in) or is pulled out: the game's place for it */
void jump_float(float x, float y, float z, int pulls, int n);       /* it floats there, the n-th thirtieth of a second; pulls: a fish is at it */
void jump_sound(s16 *pcm, int frames);
