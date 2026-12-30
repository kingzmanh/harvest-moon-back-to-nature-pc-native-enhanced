/* wings.c: butterflies and birds on the farm */
#pragma once
#include "tree.h"
extern int port_butterflies, port_birds;    /* hmbtn.ini: 0 none, 1 the farm */
void wings_ground(int w, int h, float x, float z, float step, const float *height, const u8 *kind, const u8 *wall);      /* the area from above; copied */
int  wings_ready(void);
void wings_step(const view_t *v);           /* they live a little */
extern int wings_shade;                    /* 1: only the shadows are drawn, before the flowers and stones stand on the ground; 2: without them; 0 both at once */
void wings_draw(const view_t *v, int sunny, int trees);      /* them and their shadows */
int  wings_fly(int i, float p[3]);          /* where butterfly i is: 0 there is none, 1 it sits, 2 it flies; -1: no more of them */
void wings_shoo(int i, const float p[3]);   /* somebody has jumped at it from there: up and away */
int  wings_tell(void *to, int most);        /* two games: the butterflies are the same in both, one game leads */
void wings_hear(const void *from, int n);
/* from the others */
int  flowers_count(void);                   /* flowers.c: 0 when none grow */
void flowers_head(int i, float p[3]);       /* where the head of a flower is now, the wind has it */
int  tree_perches(void);                    /* tree.c: branches one can sit on, of all trees */
void tree_perch(int i, float p[3]);         /* where that branch is now */
void tree_rustle(const float p[3], float much);      /* somebody lands in the leaves there, or leaves */
float snow_top(float x, float z);           /* snow.c: how high the snow lies there */
