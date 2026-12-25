/* apples.c: the apples that lie under the farm's tree, and the one that he carries, as real things */
#pragma once
#include "tree.h"
extern int port_apples;                     /* hmbtn.ini: 0 the game's own picture, 1 real ones */
int  apples_ready(void);
void apples_begin(void);                    /* a scene begins */
void apples_list(int more, float x, float y, float z);          /* what the game has lying about: more 0 begins the list anew */
int  apples_held(const glr_vtx_t *v, const glr_prim_t *p);      /* is this triangle the picture of the one that he carries? */
int  apples_step(const view_t *v);          /* which ones are near; how many. Before the sun looks at them */
void apples_sunpass(const float *m);        /* into the map of what the sun sees: 3 x 4 */
void apples_draw(const view_t *v, int sunny, int trees, int rain);
int  apples_break(float x, float y, float z);                /* one hits the ground: 1 ours falls apart, not the old picture */
void apples_clock(int clear);               /* a thirtieth of a second for those */
int  apples_at(float x, float z, float r);  /* does one lie there? */
