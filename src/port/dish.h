/* dish.c: what he has just cooked steams in his hands until it is cold */
#pragma once
#include "tree.h"
#include "glr.h"
extern int port_dish;                       /* hmbtn.ini: 1 hot food steams, 0 none */
void dish_cooked(void);                     /* he holds it now */
void dish_see(const glr_vtx_t *v, const glr_prim_t *p);        /* a picture that the game draws */
int  dish_ready(void);
void dish_draw(const view_t *v, GLuint fbo, int w, int h, int sunny);
