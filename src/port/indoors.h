/* indoors.c: the weather as it is seen and heard from inside: rain on the roof, thunder and lightning, the blizzard round the house */
#pragma once
#include "tree.h"
extern int port_indoors;                    /* hmbtn.ini: 0 in the rooms nothing but the game's own rain */
int  indoors_ready(void);                   /* is he under a roof that the weather can be heard on? */
int  indoors_glass(void);                   /* what runs down the windows: 0 nothing, 1 rain, 2 a storm */
void indoors_step(void);                    /* once for every picture */
void indoors_sound(s16 *pcm, int frames);   /* adds the roof and the wind */
