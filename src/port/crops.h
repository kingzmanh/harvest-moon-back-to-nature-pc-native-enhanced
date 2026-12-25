/* crops.c: what he grows on the field, as plants */
#pragma once
#include "tree.h"
extern int port_crops;                      /* hmbtn.ini: 0 the game's own pictures, 1 plants */
int  crops_ready(void);
int  crops_take(u32 code, u32 stage);       /* does a plant of ours stand for that one? Then the game leaves its picture out */
int  crops_at(float x, float z, float r);   /* does one stand there? */
int  crops_step(const view_t *v);           /* which ones are near; how many. Before the sun looks at them */
void crops_sunpass(const float *m);         /* into the map of what the sun sees: 3 x 4 */
void crops_draw(const view_t *v, int sunny, int trees, int rain);
