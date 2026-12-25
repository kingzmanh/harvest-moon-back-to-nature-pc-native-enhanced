/* after.c: what a storm leaves behind. For a day there are torn twigs under the trees and in the
 * open, and on the beach a line of seaweed, shells and driftwood where the waves came to;
 * less of it in the evening. The torn leaves are leaves.c's. Storms come in summer only. */
#pragma once
#include "tree.h"
extern int port_after;                      /* hmbtn.ini: 1 a storm leaves something behind, 0 nothing */
void after_day(int sky);                    /* a new day has begun; sky: the weather of the one before */
void after_saved(const u8 *data, u32 n);    /* the days since the storm belong to each save */
void after_read(const u8 *data, u32 n);
void after_start(void);
float after_share(void);                    /* how much still lies there: 0 nothing .. 1 the morning after, times the slider */
int  after_leaving(void);                   /* half of it is going now, each piece when it is out of the picture */
void after_tick(void);
int  after_age(void);                       /* 0 the day after it, or -1 */
void after_ground(int w, int h, float x, float z, float step, const float *height, const u8 *kind, const u8 *wall);      /* the area from above; copied */
int  after_open(float x, float z);          /* the hoed field and what stands on it: nothing lies there */
int  after_ready(void);
int  after_step(const view_t *v);           /* how many can be seen */
void after_sunpass(const float *m);
void after_draw(const view_t *v, int sunny, int trees, int rain);
