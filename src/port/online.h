/* online.c: co-op between two computers: who invites, who joins, what the page "Online" says and does, the small
 * windows in the game about it, and the other player's movements without the hiccups of the way. */
#pragma once
#include "link.h"
extern int port_onlinerouter, port_onlinenear, port_onlineping, port_onlinesmooth, port_onlinereport;
void online_tick(void);                 /* every vertical blank */
void online_end(void);                  /* the program ends */
int  online_on(void);                   /* invited, joining or together */
int  online_guest(void);                /* I am on his farm, with his weather and animals */
/* the page: rows with a button */
enum { ON_INVITE, ON_CODE, ON_REPLY, ON_ASKS, ON_JOIN, ON_MINE, ON_NEAR1, ON_NEAR2, ON_NEAR3 };
typedef struct { char text[80], hint[120], button[32]; int usable; } online_row_t;      /* button: "one|two" for two of them */
void online_row(int id, online_row_t *r); void online_press(int id, int k); int online_asked(void);      /* somebody nearby waits for an answer */
/* from the link */
void online_came(void); void online_left(const u16 *name); void online_seen(const person_t *p, float ago); void online_rules(const u8 *p, u32 n);
const person_t *online_smooth(const person_t *now);      /* how he is drawn at this moment */
int  online_note(int k, char *text);    /* the k-th small window; 0: no more */
/* menu.c: the settings that both must have alike; the first player's count while they play */
int  menu_rules(int *to, int most); void menu_rules_set(const int *v, int n); void menu_rules_back(void); int menu_online(void);      /* menu_online: the page is open */
