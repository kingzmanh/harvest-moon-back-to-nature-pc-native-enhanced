/* soil.c: the hoed squares of the field and of the greenhouse */
#pragma once
#include "sun.h"
extern int port_soil;                       /* hmbtn.ini: 0 the game's own flat squares, 1 real furrows that get wet and dry again */
int  soil_ready(void);
void soil_tick(void);                       /* once a tick of the game */
void soil_where(GLuint prog);                /* for the puddles: u_hoed and u_squares (unit 13) */
void soil_draw(const view_t *v, GLuint fbo, int w, int h, int sunny);        /* before the shadows fall on it */
