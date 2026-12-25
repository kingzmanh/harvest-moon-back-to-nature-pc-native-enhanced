/* fireflies.c: fireflies along the fresh water on clear summer nights */
#pragma once
#include "tree.h"
extern int port_fireflies;                  /* hmbtn.ini: 1 fireflies on summer nights, 0 none */
int  fireflies_ready(void);
void fireflies_ground(int w, int h, float x, float z, float step, const float *height, const u8 *kind, const u8 *wall);      /* the area from above; copied */
void fireflies_begin(void);                 /* a picture begins */
void fireflies_scene(const view_t *v, GLuint fbo, int w, int h);
int  fireflies_tint(u32 packet, int r, int g, int b, int dimmed);       /* the night's darkness is coming over the picture; dimmed: it has already. 1: seen to */
