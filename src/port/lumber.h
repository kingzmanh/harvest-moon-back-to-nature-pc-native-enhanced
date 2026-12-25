/* lumber.h: the wood in the forest: two piles of logs, the stump, the chopping block, split wood along the hut */
#pragma once
#include "glr.h"
typedef struct { float p[3], n[3], at[4], open, piece[4]; } wood_t;      /* as in stones.c */
typedef struct { int first, count; float root[4], own[4]; } lumber_t;    /* corners; place and size of a dot; turn, a number of its own, kind, - */
void lumber_area(u32 tmd);
int  lumber_things(const lumber_t **list, const wood_t **corners, int *ncorner);       /* how many */
void lumber_object(u32 ob, int back);
int  lumber_hides(u32 prim);
