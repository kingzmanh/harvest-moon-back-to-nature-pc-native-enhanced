/* critters.c: the small animals of the land */
#pragma once
#include "tree.h"
extern int port_critters;                   /* hmbtn.ini small_animals: 1 squirrels, rabbits, frogs, dragonflies, a hedgehog, crabs and ducks, 0 none */
int  critters_ready(void);
void critters_step(const view_t *v);
void critters_draw(const view_t *v, int sunny);     /* before the water: it mirrors them */
void critters_over(const view_t *v, int sunny);     /* after it: what flies over it on clear wings */
typedef struct { float p[3], face, run, beat, look, eat, joy, held, near_, up, low, bow, reach, air, rear, paw, wash, nap; int coat; } puss_t;      /* near_: as if so far away, 0 as it is */
void critters_puss(const view_t *v, int sunny, const puss_t *c);     /* the cat of the farm (cat.c) in the round */
void critters_rises(float r[4][4]);         /* where one of them has touched the water; in the places that the fish leave free */
void critters_wakes(float w[3][4]);         /* the ducks that swim: x, z, which way, how strongly */
GLuint critters_mirror(const view_t *v, int w, int h, int sunny, float level, float at[3][4]);       /* the ducks upside down in the water, and where they are */
/* from others, for them */
void wings_box(float b[4]);                 /* wings.c: the land, from x, z to x, z */
int  wings_grass(float x, float z);
int  tree_trunk(int i, float up, float q[3]);       /* tree.c: the middle of its trunk that far up, x, z, and how thick it is; 0 it has none that is known */
void snow_print(float x, float z, float dx, float dz, float len, float wide);       /* snow.c: a paw */
void nature_frog(const float p[3], int plop);       /* nature.c */
