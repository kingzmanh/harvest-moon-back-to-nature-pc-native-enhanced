/* weeds.c: the weeds on the farm's field as real plants */
#pragma once
#include "tree.h"
extern int port_weeds;                      /* hmbtn.ini: 0 the game's own pictures, 1 plants */
int  weeds_ready(void);
void weeds_begin(void);                     /* a scene begins */
int  weeds_break(float x, float y, float z);        /* one is cut there: 1 when its leaves fly, 0 when the game shows it */
void weeds_clock(int clear);                /* the game's clock went on by one step; clear: none fly any more */
int  weeds_held(const glr_vtx_t *v, const glr_prim_t *p);       /* is this triangle the picture of a weed in his hands? It is left out, a plant takes its place */
int  weeds_step(const view_t *v);           /* which ones are near; how many. Before the sun looks at them */
void weeds_sunpass(const float *m);         /* into the map of what the sun sees: 3 x 4 */
void weeds_draw(const view_t *v, int sunny, int trees, int rain);
int  weeds_at(float x, float z, float r);   /* does one stand there? */
