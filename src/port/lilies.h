/* lilies.c: water lilies and reeds in the lake. None in the farm's pond and the river: the user wants those clear */
#pragma once
#include "tree.h"
extern int port_lilies;                     /* hmbtn.ini water_plants: 1 they grow there, 0 none */
int  lilies_ready(void);
int  lilies_step(const view_t *v);          /* which ones are near; how many. Before the sun looks at them */
void lilies_sunpass(const float *m);        /* into the map of what the sun sees: 3 x 4 */
void lilies_draw(const view_t *v, int sunny, int rain);       /* before the water: it mirrors them */
int  lilies_at(float x, float z, float r);  /* does a leaf or a reed stand in the water there? */
int  lilies_leaf(int i, float p[3], float *r);        /* a leaf that carries a frog: where it lies, how large; 0: there is none with this number */
/* from others */
int  water_still(float x, float z, float *shore, float *y);     /* water.c: water that stands (the pond, the lake): how far the bank is, how high it lies */
