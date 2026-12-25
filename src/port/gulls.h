/* gulls.c: seagulls at the sea */
#pragma once
#include "tree.h"
extern int port_gulls;                      /* hmbtn.ini: 1 seagulls at the beach, 0 none */
int  gulls_ready(void);
void gulls_step(const view_t *v);           /* they live a little */
void gulls_draw(const view_t *v, int sunny);        /* before the water, so that it mirrors them */
/* from wings.c, which knows the ground and how to throw a shadow */
int   wings_spot(float x, float z, float *q);       /* may a bird stand there? q: where its feet are */
int   wings_land(void);                     /* counts the areas that came up */
float wings_top(float x, float z);          /* the highest thing there; y grows downwards */
void  wings_shadows(const view_t *v, int sunny, const float (*who)[8], int n);      /* each: place, way it looks, half length and width of the body, half span and depth of the wings */
