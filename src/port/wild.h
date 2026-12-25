/* wild.c: the wild flowers and mushrooms that one can pick up, and the one that he carries, as real things */
#pragma once
#include "tree.h"
extern int port_wild;                       /* hmbtn.ini: 0 the game's own pictures, 1 real ones */
int  wild_known(int code);                  /* is it one of ours, and are they on? */
void wild_begin(void);                      /* a scene begins */
void wild_list(int code, float x, float y, float z);        /* what the game has lying about: code 0 begins the list anew */
int  wild_held(const glr_vtx_t *v, const glr_prim_t *p);    /* is this triangle the picture of the one that he carries? */
int  wild_step(const view_t *v);            /* which ones are near; how many. Before the sun looks at them */
void wild_sunpass(const float *m);          /* into the map of what the sun sees: 3 x 4 */
void wild_draw(const view_t *v, int sunny, int trees, int rain);
int  wild_break(int code, float x, float y, float z);       /* one hits the ground: 1 ours falls apart, not the old picture */
void wild_clock(int clear);                 /* a thirtieth of a second for those */
int  wild_at(float x, float z, float r);    /* does one stand there? */
