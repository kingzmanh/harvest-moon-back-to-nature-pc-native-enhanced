/* steps.c: what his feet sound like on grass, earth, stone, wood ... */
#pragma once
extern int port_steps;                      /* hmbtn.ini: 1 every ground sounds its own way, 0 one step for all, as the game has it */
int  steps_sound(void);                      /* the game plays his step: 1 if ours is heard instead */
void steps_mix(s16 *pcm, int frames);
void hear_step(int ground, int run); void hear_crunch(int sandy, int run); int hear_game(int id, u32 from);        /* hear.c */
int steps_his(int kind, int run);          /* the other player in co-op sets a foot down */
void steps_begin(void);                     /* before a picture: no area yet */
void steps_area(u32 tmd);                   /* an area that is on screen */
