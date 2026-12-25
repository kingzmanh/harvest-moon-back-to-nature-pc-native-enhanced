/* leaves.c: petals from the cherry trees in spring, coloured leaves in autumn */
#pragma once
#include "tree.h"
extern int port_leaves;                     /* hmbtn.ini: 1 petals and leaves fall, 0 none */
int  leaves_ready(void);
void leaves_ground(int w, int h, float x, float z, float step, const float *height, const u8 *kind, const u8 *wall);      /* the area from above; copied */
void leaves_draw(const view_t *v, int sunny, int trees, int rain);
