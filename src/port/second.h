/* second.c: the second player's game on the same computer */
#pragma once
#include <windows.h>
extern int port_coop, port_coopview, port_cooppads, port_coopsound, port_first;        /* a second player; how the two share the screen; controllers swapped; his game is heard; this is the first player's game */
void second_disc(const char *path); void second_init(void); void second_tick(void); int second_on(void); void second_hear(const unsigned char *p, unsigned n);
int second_plays(int nth, int of); int second_keys(int of); int second_front(void);
HWND platform_hwnd(void); void platform_place(int bare, int x, int y, int w, int h); void platform_unplace(const RECT *r, int full); int platform_full(int change);
void menu_again(void); void ini_save(const char *name, int v);
int link_open(int role, int port); void link_close(void); int link_up(void);
