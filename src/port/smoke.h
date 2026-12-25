/* smoke.c: smoke from the chimneys, in the morning and in the evening */
#pragma once
#include "tree.h"
extern int port_smoke;                      /* hmbtn.ini: 1 the chimneys smoke, 0 only the game's own over the hut in the forest */
void smoke_area(u32 tmd);                   /* an area's model came up: which chimneys has it? */
int  smoke_ready(void);                     /* is there a chimney in this scene? */
void smoke_draw(const view_t *v, GLuint fbo, int w, int h, int sunny);
void puffs_draw(const view_t *v, GLuint fbo, int w, int h, float (*inst)[8], int n, int steam, int sunny);      /* also for breath.c and steam.c */
void smoke_object(u32 ob, int back);        /* the old column over the hut stays out */
int  smoke_hides(u32 prim);
int  smoke_flue(float x, float y, float z);   /* is this the top of a chimney? no puddle stands there */
int  smoke_warm(u32 prim, const float *a, const float *b, const float *c);        /* a flue with a fire below it, or the old column: no snow stays there */
