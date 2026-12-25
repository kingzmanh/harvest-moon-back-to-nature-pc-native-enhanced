/* catch.c: the fish that he has caught, as real ones in his hands; and what his line does to the water */
#pragma once
#include "tree.h"
extern int port_catch;                      /* hmbtn.ini: 0 the game's own pictures, 1 real fish */
extern int port_cast;                       /* 0 the game's own little splash, 1 drops and rings where the line, or what he throws, hits the water */
void catch_begin(void);                     /* a scene begins */
int  catch_held(const glr_vtx_t *v, const glr_prim_t *p);   /* is this triangle the picture of a fish that he holds or throws? */
int  catch_step(const view_t *v);           /* before the sun looks at them */
void catch_sunpass(const float *m);
void catch_draw(const view_t *v, int sunny, int trees, int rain);
extern int port_lamp;                       /* 0 the lamp of the new angler is only paint, 1 it shines a little */
void catch_lamp_begin(void);
void catch_lamp(const view_t *v, GLuint fbo, int x, int y, int w, int h);        /* the scene is drawn, its depth in fbo from x, y on */
int  catch_tint(u32 packet, int r, int g, int b, int dimmed);                    /* the game darkens the picture for the night */
