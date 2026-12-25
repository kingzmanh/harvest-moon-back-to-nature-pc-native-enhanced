/* menu.c: the line on top of the window and the Video settings */
#pragma once
#include <SDL.h>
void menu_init(SDL_Window *w);
void menu_show(int on);             /* hidden in full screen */
void menu_event(const SDL_Event *e);
void menu_next_scale(void);         /* F3 */
void menu_widescreen(void);         /* F2 */
void menu_settings(void);           /* F1: the window with all switches and sliders */
void menu_test(const char *name, int n);
