/* tracks.c: what the animals leave in the snow, each its own print */
#pragma once
#include "tree.h"
extern int port_tracks;                     /* hmbtn.ini animal_tracks: 1 they leave tracks in the snow, 0 only people do */
enum { T_BOOT, T_PAW_OLD, T_HOOF_OLD, T_FILL, T_BIRD, T_PAW, T_CLOVEN, T_HORSE, T_HARE };       /* the shapes in snow.c */
typedef struct { int kind, animal; float len, wide, step, side, back; } gait_t;       /* a print's halves, from one to the next, how far beside the line, and how far behind the hind foot comes (0: two feet) */
const gait_t *tracks_of(float x, float z, float size);          /* who stands there, and how does he walk? */
int  tracks_plain(int kind);                /* the same for sand and mud, which know three shapes */
int  tracks_on(void);                       /* do animals leave prints in this snow? */
void tracks_bird(float x, float y, float z, float face, float size, float deep);        /* a small bird has come down there, with both feet */
void tracks_rabbit(float x, float z, float c, float s, float n, float deep);        /* one hop has ended */
void tracks_cat(float x, float z, float dx, float dz, float deep);
void tracks_step(int fresh);                /* once for every picture; fresh: the snow has no tracks yet: here is what went by before he came */
/* from snow.c */
void snow_press(float x, float z, float dx, float dz, float len, float wide, int kind, float deep);
/* from wings.c */
int  wings_spot(float x, float z, float *q);
void wings_box(float b[4]);
