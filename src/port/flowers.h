/* flowers.c: wild flowers in the farm's grass, other ones in every season */
#pragma once
#include "tree.h"
extern int port_flowers;                    /* hmbtn.ini: 0 none, 1 the farm */
typedef struct { float x, y, z, dx, dz; } bed_t;        /* a place well inside the grass, and how the ground slopes */
void flowers_ground(const bed_t *bed, int n);           /* where they may grow; the list is copied */
int  flowers_ready(void);                   /* do any grow in this scene? */
int  flowers_season(void);                  /* whose flowers grow now */
int  flowers_clocks(void);                  /* how many white dandelions */
void flowers_clock(int i, float q[3]);      /* where the head of one is now */
void flowers_draw(const view_t *v, int sunny, int trees, int rain);
