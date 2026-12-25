/* sand.c: the beach. Fine sea sand with the ripples of the wind, wet where the waves
 * come; whoever walks there leaves footprints, until the sea, the rain or time takes them. */
#pragma once
#include "sun.h"
extern int port_sand;                       /* hmbtn.ini: 0 the game's own beach, 1 new sand with footprints and steps */
void sand_ground(int w, int h, float x, float z, float step, const float *map);      /* the area from above: height, sand 0..1, light, nothing (4 floats); 0: no sand here */
int  sand_ready(void);
void walkers(const view_t *v);              /* snow.c: the feet of everybody but the player */
int  sand_at(float x, float z);             /* is there bare sand? */
void sand_press(float x, float z, float dx, float dz, float len, float wide, int kind);        /* a foot */
void sand_shape(GLuint prog);               /* for the sun: u_sand and u_ground (unit 6), how the beach lies; u_sand.z 0: no sand */
void sand_draw(const view_t *v, GLuint fbo, int w, int h, int sunny);        /* before the shadows fall on it */
