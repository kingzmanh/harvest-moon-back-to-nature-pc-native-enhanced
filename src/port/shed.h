/* shed.c: in winter snow slides from the branches now and then, and lands with a puff */
#pragma once
#include "tree.h"
extern int port_shed;                       /* hmbtn.ini: 0 it stays on the trees */
void shed_day(int sky);                     /* a new day has begun; sky: the weather of the one before */
void shed_saved(const u8 *data, u32 n);     /* the game has written this save */
void shed_read(const u8 *data, u32 n);      /* it has read this one .. */
void shed_start(void);                      /* .. and starts with it */
int  shed_dry(void);                         /* the days since it last snowed */
u32  shed_dawn(void);                        /* when this day began */
void shed_step(void);                       /* once for every picture */
void shed_draw(const view_t *v, int sunny); /* when the trees are drawn */
void shed_sound(s16 *pcm, int frames);
void shed_same(int dry, u32 dawn);       /* two games: the days without snow are those of the first player */
