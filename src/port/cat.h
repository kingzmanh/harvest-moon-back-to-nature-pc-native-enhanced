/* cat.c: the cat of the farm */
#pragma once
#include "tree.h"
#include "sun.h"
extern int port_cat;                        /* hmbtn.ini cat */
extern int port_catcoat;                    /* cat_colour: 0 orange, 1 black and white, 2 grey, 3 three colours */
extern int port_catshape;                   /* cat_shape: 0 a picture like the dog, 1 in the round */
extern int port_catdog;                     /* cat_and_dog: they play with each other */
extern int port_catplays;                   /* cat_plays: she hunts butterflies and things in the grass */
int  cat_bowl(float at[2]);                 /* where her bowl stands, 0 when there is none: no grass and no flower grows on that spot */
void cat_begin(void);                       /* a scene begins */
int  cat_held(const glr_vtx_t *v, const glr_prim_t *p);     /* is this triangle the game's picture of her in his arms? */
void cat_saved(const u8 *data, u32 n);      /* how well they know each other belongs to each save */
void cat_read(const u8 *data, u32 n);
void cat_start(void);
void cat_sound(s16 *pcm, int frames);
int  cat_ready(void);
extern int port_cathouse;                   /* cat_house: she comes into his house of an evening, in rain and in snow */
extern int port_catbasket, port_catinner;    /* cat_basket: Gotz sells a bed for her; cat_inner: a second bowl, in the house */
int  cat_basket_sold(void);                 /* can he buy it? */
void cat_basket_buy(void);
void catshop_test(void);
int  cat_inside(void);                      /* is he in his house, and may she be there? */
int  cat_cards(const view_t *v, const float *at, wall_t *out, int most);     /* what a light there sees of her, 0 the sun */
int  cat_foot(float (*f)[4], int most);     /* where she and her things stand there */
int  cat_things(wall_t *out, int most);     /* what a light sees of her things */
int  cat_step(const view_t *v);             /* once for every picture, before the sun looks; how many there are */
void cat_sunpass(const float *m);           /* into the map of what the sun sees: 3 x 4 */
void cat_draw(const view_t *v, int sunny);
