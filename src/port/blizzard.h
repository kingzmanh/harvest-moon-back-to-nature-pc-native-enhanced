/* blizzard.c: the blizzard of the winter: driving snow, white walls that roll over the land, snow blown off roofs and trees, and the howl */
#pragma once
#include "tree.h"
extern int port_blizzard;                   /* hmbtn.ini: 1 a real blizzard, 0 thick snowfall */
int  blizzard_ready(void);
float blizzard_fury(void);                  /* how bad today is: 1 on two days of ten, else a quarter to a half */
void blizzard_ground(int w, int h, float x, float z, float step, const float *height, const u8 *kind);     /* the area from above */
void blizzard_draw(const view_t *v, GLuint fbo);        /* when all else is drawn */
void blizzard_sound(s16 *pcm, int frames);
