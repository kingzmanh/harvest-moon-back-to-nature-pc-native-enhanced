/* flats.c: people, animals, stones and weeds throw real shadows in place of the round dots */
#pragma once
#include "sun.h"
extern int port_flats;
void flats_begin(void);                                         /* a scene begins */
int  flats_dot(float cx, float cy);                             /* a round dot: 1 leave it out */
void flats_part(const glr_vtx_t *v, const glr_prim_t *p);       /* every other triangle of the scene */
float flats_ground(const float *eye, const float *d, float q);  /* how far along d the ground is, for somebody the game sorts at q */
int  flats_cards_at(const view_t *v, const float *at, float reach, const wall_t **out);      /* the same, towards a lamp */
int  flats_feet(float (*out)[4], int most);                     /* where those stand that had a round dot, and how wide it is; after flats_cards */
int  flats_cards(const view_t *v, const wall_t **out);          /* the pictures as cards towards the sun, corners */
