/* water.c: the farm's river and its pond: clear water over a bed of stones, that bends
 * the light and mirrors what stands on its banks. The river flows. */
#pragma once
#include "tree.h"
extern int port_water;                      /* hmbtn.ini: 0 the game's own water, 1 clear water in the farm's river */
int  water_ready(void);                     /* is there a river in this scene, and is it ours? */
void water_area(u32 tmd);                   /* the area's model: where the river lies */
int  water_hides(const glr_prim_t *p);      /* is this triangle the game's own river? It is left out */
void water_draw(const view_t *v, GLuint fbo, int w, int h, int sunny, int trees);      /* when all that stands on the banks is drawn */
void water_object(u32 object, int back);    /* before and after the game draws one object of the area */
int  water_sea(void);                       /* the beach, and the sea is ours */
int  water_takes(u32 prim);                 /* a face of the area that is left out for our water? */
int  water_sand(u32 at);                    /* a tile of the sea's edge that shows the beach's sand instead (at: its picture) */
extern int port_ice;                        /* hmbtn.ini: 1 in winter ice grows along the banks, 0 not */
int   water_iced(float x, float z);         /* so near the bank that ice may lie there */
float ice_wide(void);                       /* how far it reaches from the bank; 0 none */
float water_floor(float x, float z);         /* the height of sand heaped up there, or 1e9 */
void water_heap(const view_t *v, GLuint fbo);        /* draws it, into the game's own picture */
void water_bay(GLuint prog);                /* u_pool and u_table (unit 5): how the sea lies; u_pool.z 0: there is none */
int  water_wet(float x, float z, float *y);  /* fresh water at that place (not the sea), whoever draws it; y: how high it stands */
int  water_open_sea(float x, float z, float *y);        /* the sea, well away from the beach */
int  water_hot(float x, float z, float *y);        /* water of the mountain spring at that place: how high it stands */
int  water_mirror(float x, float z, float *y);       /* for lights over it: 1 the river or lake at y, 2 the pond too; 0 it is not ours */
float water_pond(void);
int  water_covers(float x, float z);        /* is there water at that place (not on the farm)? */
/* for the fish: 0 the river, 1 the pond */
int   water_body(int which);                /* is it there, and is it ours? */
float water_level(int which);
void  water_box(int which, float box[4]);   /* from x, z to x, z */
void  water_place(int which, float x, float z, float *shore, float *deep, float flow[2]);       /* how far the bank is (below 0: on land), how deep, the way it runs */
void  water_across(float x, float part, float *z);      /* the river there: 0 one bank, 1 the other */
/* nightsky.h: stars and the moon in it */
extern int port_nightsky;                   /* hmbtn.ini: 1 the stars and the moon are mirrored in the water, 0 not */
int  nightsky_ready(void);
void nightsky_begin(void);                  /* a picture begins */
void nightsky_scene(const view_t *v, GLuint fbo, int w, int h);
int  nightsky_tint(u32 packet, int r, int g, int b, int dimmed);       /* as fireflies_tint */
