/* storm.c: a real storm on the farm: dark clouds, lightning, thunder, sheets of rain */
#pragma once
#include "tree.h"
extern int port_storm;                      /* hmbtn.ini: 0 the storm is only stronger rain, 1 a real one */
extern int port_shake;                      /* hmbtn.ini: 1 the game shakes the picture in a storm, as it always did, 0 it stays still */
extern float storm_flash;                   /* how bright the lightning is now, 0..1 */
extern float storm_dir[3];                  /* towards the lightning; y points down */
int  storm_ready(void);                     /* is there a storm in this scene? */
void storm_inside(void);                   /* the same for a room: no bolt to be seen, but its light and its thunder */
void storm_step(const view_t *v);           /* once for every picture, before the light is worked out */
void storm_draw(const view_t *v, GLuint fbo);           /* on everything but the drops */
void storm_ground(int w, int h, float x, float z, float step, const float *height, const u8 *kind);       /* the area from above */
void storm_sound(s16 *pcm, int frames);     /* adds the thunder */
