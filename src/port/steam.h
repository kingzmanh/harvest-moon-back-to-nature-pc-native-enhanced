/* steam.c: steam rises from the stove for a while when he has cooked */
#pragma once
#include "tree.h"
extern int port_steam;                      /* hmbtn.ini: 1 steam from the stove, 0 none */
int  steam_ready(void);
void steam_draw(const view_t *v, GLuint fbo, int w, int h);
