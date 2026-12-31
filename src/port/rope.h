/* rope.h: the tangled ropes on the beach (spring and autumn) */
#pragma once
#include "lumber.h"
extern int port_ropes;                      /* hmbtn.ini: 0 the game's own picture of them, 1 real ones on the new sand */
#define ROPES 4
int  rope_piece(u32 at, const float *x, const float *z, const float *u, const float *v, int n);      /* grass.c, while it looks at the area: is this a piece of that picture? */
void rope_begin(void);                      /* a new area */
int  rope_ready(void);
int  rope_things(const lumber_t **list, const wood_t **corners, int *ncorner);
void rope_sand(GLuint prog);                /* for the sand: where they lie, and unit 8: how high, how near */
int  rope_under(float x, float z);          /* 0 no rope near, 1 only sand of its picture, 2 the rope itself */
