/* nature.c: what is heard outdoors besides the music: birds, crickets, the river */
#pragma once
#include "tree.h"
extern int port_nature;                     /* hmbtn.ini: 1 birds in the morning, crickets at night, the river nearby; 0 none */
int  nature_ready(void);
void nature_ground(int w, int h, float x, float z, float step, const float *height, const u8 *kind);     /* the area from above; copied */
void nature_scene(const view_t *v);         /* the scene is drawn: who sings, and from where */
void nature_sound(s16 *pcm, int frames);    /* adds it all */
/* from the others */
float spu_master(void);                     /* spu.c: 0..1, the game fades it when an area is left */
int  wings_bird(int i, float p[3], int *kind);       /* wings.c: -1 no more, 0 not here, 1 flies, 2 on the ground, 3 on a branch; kind 0 sparrow, 1 robin, 2 blue tit, 3 bullfinch */
int  water_falls(float p[3]);               /* water.c: is there a waterfall, and where does it come down? */
