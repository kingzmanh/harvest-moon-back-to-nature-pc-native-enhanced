/* hotspring.c: steam rises from the hot spring on the mountain */
#pragma once
#include "tree.h"
extern int port_hotspring;                  /* hmbtn.ini: 1 real steam over the hot spring, 0 the thin haze of the new water */
int  hotspring_ready(void);
int  hotspring_in(float x, float z);         /* is that place in the hot water? Nothing lives there */
GLuint hotspring_noise(void);               /* lumps on lumps in space, without a seam: three of them */
GLuint hotspring_veil(void);                /* the steam as it was drawn last, by itself; a = how much it covers. For what is laid on the water later */
void hotspring_draw(const view_t *v, GLuint fbo, int w, int h, int sunny);
