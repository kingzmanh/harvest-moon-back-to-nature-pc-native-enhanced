/* net.c: the way between two computers. One invites, the other one joins with his invite code. */
#pragma once
#include "port.h"
enum { NET_OFF, NET_OPENING, NET_OPEN, NET_TRYING, NET_ON };       /* the invite code is being made; waiting for him; looking for the inviting one; both are there */
enum { NET_OK, NET_BADCODE, NET_NOTMINE, NET_NOSOCKET, NET_NOCRYPT };       /* what net_join and net_reply answer */
enum { NET_NO_VERSION = 1, NET_NO_BUSY, NET_NO_DECLINED };
enum { NET_WAY_INTERNET = 1, NET_WAY_HOME, NET_WAY_RADMIN, NET_WAY_VPN };
int  net_invite(int door);              /* door: ask the router to let him in */
int  net_join(const char *code, int door);
int  net_reply(const char *code);       /* the other one's reply code: for routers that let nobody in unasked */
void net_stop(void);
int  net_state(void);
int  net_refused(void);                 /* why the inviting game says no: NET_NO_... */
int  net_code(char *to, u32 room);      /* my invite code or my reply code; 0: not there yet */
int  net_door(void);                    /* the router: 0 not asked or no answer, 1 it has opened, 2 it has, but behind it is another one */
int  net_strict(void);                  /* my router gives every way out another number: nobody finds in */
u32  net_session(void);                 /* 0 nobody; another number: somebody new, or he has begun again */
void net_drop(void);                    /* away with him */
u32  net_quiet(void);                   /* ms since the last word from him */
int  net_ping(void);                    /* there and back, ms */
int  net_loss(void);                    /* of a thousand of his packets so many got lost */
void net_send(const void *p, u32 n);    /* arrives, and in order */
void net_flush(void);                   /* now */
void net_fast(const void *p, u32 n);    /* the newest counts: may get lost, never comes before what was sent before it */
u32  net_read(void *to, u32 room);
u32  net_fast_read(void *to, u32 room);
int  net_way(void);                     /* how the two are joined: NET_WAY_... */
void net_version(int v);
/* for the report (report.c): numbers only, never an address or a code. What is counted starts again at each asking */
enum { NET_END_BYE = 1, NET_END_SILENT, NET_END_AGAIN, NET_END_FULL, NET_END_MINE };        /* why the two came apart: he went, no word from him, he began again, too much was waiting, I let go of him */
typedef struct {
    int code, door, strict, asked, answered, old_, new_, home, radmin, vpn, air;      /* my side: is my code there; the router; who tells me my address, how many did; my addresses out there (old and new kind); my networks; 1 cable, 2 Wi-Fi */
    int at_out, at_home, at_vpn, knocks, strange, back;       /* where I knock; who knocked with the right code and with a wrong one; how often he answered or knocked back */
    int six, why, waits; u32 pings, ping_min, ping_max, due, came, again, in, out, silent, holes; double ping_sum, ping_step;     /* ms / 10; packets that should have come and that came; sent again; bytes; the longest silence in ms, and how many were longer than a quarter of a second */
} net_told_t;
void net_tell(net_told_t *o);
/* nearby: the same house, the same Radmin network */
void net_local(int on);                 /* be found and look for others there */
void net_name(const u16 *name);         /* 8 letters of the game, what others see */
void net_seek(int on);                  /* again and again while somebody looks for a farm; 0: enough */
int  net_found(int i, u16 *name, int *way, int *how);     /* the farms found; how: 0 or why not, NET_NO_... */
int  net_join_found(int i); int net_asking(void);         /* he has not let me in yet */
int  net_asks(u16 *name, int *way); void net_let(int in);
/* netdoor.c: the router opens a door (UPnP, NAT-PMP) */
int  door_open(u16 port, u8 *outside, u16 *outside_port, volatile long *stop);        /* takes a few seconds; outside: its address on the internet */
void door_close(void);
unsigned net_fast_look(void *p, unsigned room, float *ago);        /* the same, not waiting for what was sent before it: only to be drawn */
