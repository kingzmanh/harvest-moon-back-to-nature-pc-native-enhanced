/* seeds.c: dandelion seeds that come loose in the wind and sail over the land */
#pragma once
#include "tree.h"
extern int port_seeds;                      /* hmbtn.ini: 1 dandelions grow and their seeds fly, 0 none */
int  seeds_ready(void);
void seeds_ground(int w, int h, float x, float z, float step, const float *height);      /* the area from above, with its roofs; copied */
void seeds_draw(const view_t *v, int sunny, int trees, int rain);
