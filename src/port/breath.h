/* breath.c: on a winter's day one sees the breath of people and animals out of doors */
#pragma once
#include "tree.h"
extern int port_breath;                     /* hmbtn.ini: 1 breath in the cold, 0 none */
int  breath_ready(void);
void breath_draw(const view_t *v, GLuint fbo, int w, int h, int sunny);
