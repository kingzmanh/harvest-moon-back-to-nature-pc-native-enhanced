/* lights.c: at night the street lamps burn and there is light in the windows */
#pragma once
#include "tree.h"
extern int port_lights;                     /* hmbtn.ini: 1 lamps and windows light up in the evening, 0 the game's dark ones */
int  lights_ready(void);
void lights_area(u32 tmd, u32 sum);         /* where its lamps stand */
void lights_scene(const view_t *v, GLuint fbo, GLuint done, int w, int h);        /* the scene is drawn: what stands where, and what the lamps see */
void lights_begin(void);                    /* a picture begins */
int  lights_is_tint(u32 packet, int r, int g, int b);    /* is this what darkens the picture at night? */
void bonfire_object(u32 ob, int back);       /* the game draws an object of the area: without its flat fire */
int  lights_tint(u32 packet, int r, int g, int b);       /* the game is about to darken the picture: 1 done, with the lights in it */
