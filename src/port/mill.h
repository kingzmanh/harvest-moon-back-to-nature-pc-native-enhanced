/* mill.c: the water wheel by the farm's bridge is wet, drips and splashes, and can be heard */
#pragma once
#include "tree.h"
extern int port_mill;                       /* hmbtn.ini: 0 the wheel is dry and silent */
typedef struct { u32 at, base; float x, y, z, angle, off, r, z0, z1; } wheel_t;      /* the axle, how far it has turned, where its first board is, how large; at: the blank it was seen, 0 never */
extern wheel_t mill_wheel;                  /* sun.c finds it among the models */
int  mill_ready(void);
void mill_step(void);                       /* once for every picture */
void mill_draw(const view_t *v, GLuint fbo, int w, int h, int sunny);
void mill_sound(s16 *pcm, int frames);
