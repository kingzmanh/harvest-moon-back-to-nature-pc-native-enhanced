/* smooth.c: sixty pictures a second */
#pragma once
#include "port.h"
extern int port_sixty, smooth_mid;       /* smooth_mid: the picture between two of the game's is being drawn; what the game has left for the drawing must stay for its own */
extern int smooth_race;     /* ... of a race of flat pictures */
extern float smooth_dx, smooth_dy;
void smooth_begin(void);
void smooth_area(u32 tmd);
void smooth_camera(gte_camera_t *c);
void smooth_env(void);
void smooth_corner(float *x, float *y, float *z);
void smooth_flat(u32 src, float x, float y, float distance);
int smooth_wait(u32 *last, u32 n);
/* glr.c: what is shown: 0 what the game says, 1 the picture between, 2 the half that begins at this line */
void glr_shows(int what, int y);
void glr_keep(int y);
int glr_same(int y);
