/* swallows.c: swallows under the roofs, from spring to autumn */
#pragma once
#include "tree.h"
extern int port_swallows;                   /* hmbtn.ini: 1 swallows, 0 none */
int  swallows_ready(void);
void swallows_area(u32 tmd, u32 sum);       /* the area whose roofs they nest under */
void swallows_step(const view_t *v);
void swallows_draw(const view_t *v, int sunny);     /* before the water, so that it mirrors them */
void swallows_rises(float r[4][4]);         /* where one has touched the water; in the places that the others leave free */
