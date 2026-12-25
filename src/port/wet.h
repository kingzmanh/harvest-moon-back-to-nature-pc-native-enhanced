/* wet.c: the clear morning after a day of rain or storm. Ground, stones and roofs are still dark and shine,
 * the puddles mirror a clear sky and shrink, drops fall from the edges of the roofs, until it all has dried. */
#pragma once
#include "sun.h"
extern int port_wet;                        /* hmbtn.ini: 0 dry as soon as the rain day is over */
extern int port_raindrops;                  /* hmbtn.ini: 0 no drops from roofs and trees then */
void wet_step(void);                        /* once for every picture: how wet it still is */
int  wet_ready(void);                       /* is anything wet in this scene, without rain? */
float wet_soil(void);                       /* the bare earth */
float wet_plants(void);                     /* 0 dry .. 1 as in the rain: grass, flowers, crops, stones on the field */
float wet_pools(void);                      /* how high the ground stands out of the puddles (u_much of pools.c) */
void wet_ground(int w, int h, float x, float z, float step, const float *height);      /* the area from above */
void wet_area(u32 tmd, u32 sum);            /* the area whose roofs drip */
void wet_draw(const view_t *v, GLuint fbo, int w, int h, int sunny);        /* before the puddles */
void wet_drips(const view_t *v);            /* when all else is drawn */
