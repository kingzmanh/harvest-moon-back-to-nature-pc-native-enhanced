/* ship.c: the ship at the beach rocks on the water */
#pragma once
#include "sun.h"
extern int port_ship;                       /* hmbtn.ini: 1 it rocks, 0 it stands still as in the original */
void ship_area(u32 tmd);                    /* an area's model is about to be drawn: which of it is the ship? */
void ship_object(u32 object, int back);     /* before and after the game draws one object of the area */
extern int ship_now;                        /* one with a part of the ship is being drawn */
int  ship_corner(int x, int y, int z, float d[3]);      /* how far that corner of it is from its old place */
int  ship_walls(wall_t *w, int n);          /* the same for what throws shadows: 1 if any moved; (0, 0): forget them */
void ship_uniforms(GLuint prog);            /* for shaders with SHIP_GLSL */
/* u_ship: roll, nod, heave, away from the pier; u_deck: 1 at the beach. A map of the ground knows the ship as
 * it lies still: ship_still() is where a place on it would be then. */
#define SHIP_GLSL \
"uniform vec4 u_ship; uniform float u_deck;\n" \
"bool aboard(vec3 w) { return u_deck > 0.5 && w.y < 920.0 && w.x > 1960.0 && w.x < 4840.0 && w.z > 4110.0 && w.z < 5390.0; }\n" \
"vec3 ship_way(vec3 w) { if (!aboard(w)) return vec3(0.0); vec3 e = w - vec3(3400.0, 760.0, 4752.0); return vec3(-u_ship.y * e.y, u_ship.y * e.x + u_ship.x * e.z + u_ship.z, -u_ship.x * e.y + u_ship.w); }\n" \
"vec3 ship_still(vec3 w) { return w - ship_way(w); }\n"
