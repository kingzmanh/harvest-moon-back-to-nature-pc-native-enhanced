/* stones.c: the stones and the wood that lie on the farm's field, as real things */
#pragma once
#include "tree.h"
extern int port_stones, port_wood;          /* hmbtn.ini: 0 the game's own pictures, 1 real ones */
int  stones_ready(void);
int  stones_take(u32 code);                 /* does this square of the field have one of ours? The game leaves its picture out */
void stones_begin(void);
void stones_test_field(void);                    /* a scene begins */
int  stones_held(const glr_vtx_t *v, const glr_prim_t *p);      /* is this triangle the picture of one that he carries? */
int  stones_step(const view_t *v);          /* which ones are near; how many. Before the sun looks at them */
void stones_sunpass(const float *m);        /* into the map of what the sun sees: 3 x 4 */
void stones_draw(const view_t *v, int sunny, int trees, int rain);
int  stones_at(float x, float z, float r);  /* does one lie there? */
