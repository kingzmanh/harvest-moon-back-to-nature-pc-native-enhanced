/* moon.c: on some nights the moon shines */
#pragma once
#include "tree.h"
extern int port_moon;                       /* hmbtn.ini: 1 moonlight on some clear nights, by chance; 0 every night is the same */
float moon_shines(float minute, float dir[3]);      /* 0 no moon .. 1 a bright one, high up; dir: towards it */
float moon_full(void);                              /* tonight's, however high it is: 0.4 a thin one .. 1 a full one */
void  moon_light(const view_t *v, GLuint fbo);      /* the finished picture in its light */
