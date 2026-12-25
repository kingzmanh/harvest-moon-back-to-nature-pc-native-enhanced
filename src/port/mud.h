/* mud.c: wet earth takes the print of a foot and sticks to the shoe; the next steps leave it on stone and boards */
#pragma once
#include "sun.h"
extern int port_mud;                        /* hmbtn.ini: 1 muddy footprints, 0 none */
int  mud_here(void);                        /* are there any in this scene, or may there be soon? */
void mud_foot(float x, float y, float z, float dx, float dz, int left);        /* a foot of his comes down */
int  mud_soft(void);                        /* is the earth so wet that everybody leaves prints? */
void mud_press(float x, float y, float z, float dx, float dz, float len, float wide, int kind);        /* somebody else's */
void mud_draw(const view_t *v, GLuint fbo, int x, int y, int w, int h, int sunny);        /* x, y: where the scene begins in that picture */
/* steps.c: what lies there. how: how wet that earth is; floor: how high it lies */
enum { NONE, GRASS, EARTH, SOIL, STONE, WOOD, HOLLOW, TILE, RUG, STRAW, WATER, MADE };      /* HOLLOW: boards with nothing under them */
int  steps_ground(float x, float y, float z, float *floor);
int  steps_hoed(float x, float z);          /* a hoed square: 1 hoed, 2 watered, 3 sown, 4 sown and watered */
