/* rooms.c: light and shadows in his house */
#pragma once
#include "tree.h"
#include "sun.h"
extern int port_rooms;                      /* hmbtn.ini: 1 daylight from the windows, lamps in the evening, real shadows; 0 as the game draws them */
float rooms_ground(const float *eye, const float *d, float q);          /* how far along that ray the floor is that he stands on */
int  glass_ready(void);                     /* is he in the greenhouse, and does our sun shine in there? */
int  glass_frame(wall_t **out);             /* its bars, for the sun */
void glass_dim(const view_t *v, GLuint fbo);        /* the night in there */
int  cave_here(void);                       /* a mine or the cave with water, whether lit by us or not */
int  rooms_lantern(float at[3], float *reach, float tone[3]);        /* the light he carries in the mines */
int  rooms_ready(void);                     /* is he in a room we light, and is it not switched off? */
void rooms_draw(u32 tmd, u32 sum, const view_t *v);      /* the room is drawn: put the light on it */
void hearth_object(u32 ob, int back);        /* the game's painted fires stay out where ours burn */
