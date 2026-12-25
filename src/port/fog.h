/* fog.c: morning fog on the farm. It comes when it would in the country: at the end of a
 * calm, clear night, most of all in autumn and after a wet day, and the sun burns it off. */
#pragma once
#include "tree.h"
extern int port_fog;                        /* hmbtn.ini: 1 fog on some mornings, 0 never */
extern float fog_now;                       /* how thick it is, 0 .. 1 */
int  fog_ready(void);                       /* the farm, and the fog is not switched off? */
void fog_ground(int w, int h, float x, float z, float step, const float *height, const u8 *kind);      /* the area from above: how high it is, where the water is */
int  fog_sky_before(void);                  /* what the weather was then */
int  fog_wet_yesterday(void);               /* did it rain the day before? Known only when that day was played */
void fog_step(void);                        /* once a picture, before the wind */
void fog_draw(const view_t *v, GLuint fbo); /* on everything but drops and flakes */
