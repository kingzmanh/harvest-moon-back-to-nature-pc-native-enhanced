/* fireworks.c: real rockets on the night of the fireworks */
#pragma once
#include "tree.h"
extern int port_fireworks;                 /* hmbtn.ini: 1 rockets and bursts, 0 the game's own flashes of colour */
int  fireworks_ready(void);
int  fireworks_on(void);                   /* one is in the sky */
void fireworks_begin(void);                /* a picture begins */
void fireworks_scene(const view_t *v, GLuint fbo, int w, int h);
int  fireworks_tint(u32 packet, int r, int g, int b, int dimmed);        /* as fireflies_tint */
