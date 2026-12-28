/* link.c: two games play one farm. Each player has a whole game of his own (his place, his bag, his menus);
 * the two tell each other what happens. */
#pragma once
#include "port.h"
typedef struct { int anim, frame, ticks; } state_t;
typedef struct { s16 kind, phase, ground, at[3]; } fly_t;       /* a thing in the air */
typedef struct {                    /* one player, every picture */
    u32 count, place, flags, area; s32 at[3]; state_t s; int tint[3], shown;       /* shown: his body was drawn, from the file that we know */
    s16 hand[2];  /* from his hands to the foot of the item: across (in half dots), down; hand[0] = 0x7FFF: as its file says */
    s16 mode, facing, item, group;  /* item: what is over his head, -1 nothing; group: how he holds it */
    s16 date[10]; u32 frames;       /* the calendar and the clock, and the pictures since its last minute */
    s16 farm, busy, wants, bed, night, holds, runs, pad; s32 wake; u16 name[9]; u32 cue; fly_t fly[3]; s16 line, rod, line_at[3], tv, wed; u16 love[5]; u32 clock, came, dawn; s32 dry; s16 past[6], soon, none, room, where, goes, pose;       /* tv: 1 + the pictures that he watches; line: his float is in the water, 2 a fish pulls */
            /* soon: only where he is now, told before the next picture begins (net.c) */
            /* goes: he is on his way into another area, bit 1: out of a room; pose: what a scene has him do, 1 + picture + 256 * number */
            /* clock: his blank; came: the blank he came to this area; dry, dawn: days without snow, when this one began; past: the day, the sky of the day before, the last storm */
            /* cue: what he feels, the heart and the like; he is in the farm part; time must stand still for him; his clock would run; he lies in bed, until that minute; the step of his night; the animal in his arms; his clock moves */
} person_t;
extern int link_role;               /* 0 alone, 1 the first player's game, 2 the second player's */
extern person_t mine, other; void guard_person(person_t *p);        /* guard.c */
int  link_live(void);               /* both are on the farm */
int  link_him(float *p, int *facing);       /* he is where I am: there he stands */
int  link_away(void);               /* the other one plays with me, but is not on the farm now: a race, the saved games */
void link_init(void);
void link_pump(void);               /* every vertical blank */
void link_frame(void);              /* every picture, at its beginning */
enum { L_SHARE = 20, L_ACTOR, L_NIGHT, L_SAVE, L_GOT, L_MINE, L_OWN, L_SETUP, L_CAT, L_FEST, L_GAME, L_MIRROR, L_NOT, L_RULES, L_SOUND, L_GIVE, L_SCENE };
void link_post(int type, const void *p, u32 n); void link_later(int type, const void *p, u32 n);
/* share.c: the farm that both have */
void share_begin(void); void share_from(const u8 *full, u32 state, u32 len); void share_take(void); extern int share_joined;
void share_send(void); void share_hear(const u8 *p, u32 n, int into); void share_look(void);
void share_actors(void); void share_actor(const u8 *p, u32 n);
void share_not(const u8 *p, u32 n); u32 share_place(void); void share_dug(const u8 *p, u32 n); void share_mount(void); void share_alone(void); void share_state(void); void share_after(void); void share_night(void); void share_wish(void); int share_waits(void);
/* cat.c: she is one and the same in both */
void cat_tell(void); void cat_hear(const u8 *p, u32 n); void cat_alone(void); int cat_dog(void); void cat_call(void); void share_touch(int end); int share_led(int i);
/* hear.c: what the other one does is heard */
int hear_game(int id, u32 from); void hear_step(int ground, int run); void hear_crunch(int sandy, int run); void hear_take(const u8 *p, u32 n); void hear_frame(void);
/* near.c: they bump into each other, one gives the other something. room: his hands (1) or his bag (2) can take it; where: the number of the place, for the map */
void near_hear(const u8 *p, u32 n); void near_frame(void);
/* fest.c: the festivals */
int fest_pair(void); void fest_tell(void); void fest_hear(const u8 *p, u32 n); void fest_alone(void);
/* scene.c: a scene of the story is seen by both */
void scene_hear(const u8 *p, u32 n); void scene_tick(void); void scene_alone(void); void scene_begin(int id); int scene_run(void); void scene_end(void); int scene_not_now(int id); int scene_on(void);
/* games.c: the races of the festivals */
void games_hear(const u8 *p, u32 n); void games_frame(void); int games_racing(void); int games_on(int g); extern int games_quiet, games_theirs, games_both;
int link_up(void); int link_listen(void); int link_far(int role); int link_is_far(void); int link_joined(void);        /* far: the other game is on another computer */
/* house.c: each has a house of his own */
typedef struct { u8 wed[12], rec[52]; u32 flags; u8 child[468]; s32 plan_from; u8 plan[240]; } family_t;      /* the wedding, the wife and the child as the game keeps them, the flags that go with them; what the second player's wife does today */
typedef struct { u16 level; u8 box[1152]; family_t fam; } house_t;
extern house_t house_two; extern u16 house_order; extern int house_view;       /* 0: this game stands in the first player's house, 1: in the second one's */
void house_out(void); void house_in(void); int house_away(void); void house_go(int v); int house_own(void); void house_start(const house_t *h); void house_frame(void); void house_new(house_t *h); void house_wives(void);
int family_bride(int v); int family_single(int v); const s16 *family_date(int v);        /* v: 0 the first player's, 1 the second one's; the bride is -1 when there is none */
extern const u8 GIRL[5];            /* Popuri, Ann, Karen, Elli, Mary; love: how fond they are of him */
int link_both(void);                /* the two play together, wherever they are */
void coop_house(int whose, int at); /* the question at the door; at -1: whose bed this is */
/* own.c: what is the second player's alone */
void own_tell(void); void own_take(void); void own_hear(const u8 *p, u32 n); void own_give(void); void own_gone(void); int own_have(void);
void own_saved(const u8 *data, u32 n); void own_read(const u8 *data, u32 n); void own_start(void);
/* coop.c: the other one's looks */
void coop_look(void);               /* right before the game draws the player's body */
void coop_news(int id, int n);      /* the other one has got something */
void coop_dish(int id, int x, int y, int z);
void coop_windows(int waits);       /* the small windows; waits: I lie in bed, he is still up */
void fest_words(int kind); /* 0, 1: I wait for him (1: and may go alone), 2: he waits for me */
void coop_wait(void);               /* the second player at the title screen: the first one has no farm open yet */
int  coop_self(void);               /* player 2 draws himself in his own clothes: 1 done */
