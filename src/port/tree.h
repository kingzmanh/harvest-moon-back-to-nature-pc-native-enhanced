/* tree.c: the area's trees */
#pragma once
#include "glr.h"
extern int port_trees;
typedef struct { float m[9], t[3], ox, oy, h; int x1, y1, x2, y2, s; float back[9]; } view_t;    /* the scene's camera and the part of VRAM it is drawn to; back: from the camera to the place, laid out like m. The game's m also stretches a little (0.4 %), turning it round is not enough: 45 units at the bridge */
void tree_area(u32 tmd);                    /* an area's model is about to be drawn */
int  tree_ready(void);                      /* are there trees to draw in this scene? */
void tree_shadows(const view_t *v);         /* on everything drawn so far */
void tree_shadow_uniforms(GLuint prog);     /* for shaders with TREE_SHADOW_GLSL */
float tree_reach(int i, float h, float ang);          /* how far its leaves reach at that height to that side, both in tree heights */
int  tree_info(int i, float q[5]);        /* the i-th of them: x, y, z, height, width; its kind (11 the apple tree), or -1 */
void tree_draw(const view_t *v);
int  tree_hides(u32 prim);                  /* is this one of the old trees' polygons? */
void tree_sunpass(const float *m);          /* into the map of what the sun sees: 3 x 4 */
void tree_lamppass(const float *at, float reach);        /* what a lamp there sees of them, straight down */
typedef struct { float a[4], b[4]; } nosnow_t;       /* a strip of a tree without snow: from a to b in tree heights from its foot, a[3] how wide, b[3] 0 white .. 1 bare */
extern int (*tree_nosnow)(int tree, nosnow_t *q);    /* shed.c: up to TREE_BARE of them */
#define TREE_BARE 24
void tree_swing(void);
void tree_places(GLuint prog);              /* u_tree[16] (x, y, z, height) and u_trees */
/* how dark the trees make a place: 0 not at all, 1 full shadow. One picture of each kind of tree seen from the sun. */
#define TREE_MAX 16       /* the nearest ones */
#define TREE_SHADOW_GLSL \
"layout(binding=3) uniform sampler2DArray u_sunmask; uniform vec4 u_tree[16]; uniform vec3 u_treebend[16]; uniform int u_trees; uniform vec3 u_sun; uniform float u_cloudy;\n" \
"float tree_shadow(vec3 w) {\n" \
"  float d = 0.0;\n" \
"  for (int i = 0; i < u_trees; i++) {\n" \
"    float s = u_tree[i].w, up = (u_tree[i].y - w.y) / s; if (up > 0.35) continue;\n" \
"    vec2 q = (w.xz - u_tree[i].xz) / s - u_sun.xz / u_sun.y * up; if (dot(q, q) > 4.0) continue;\n" \
"    vec2 far = -u_sun.xz / u_sun.y; q -= u_treebend[i].xy * pow(clamp(-dot(q, far) / dot(far, far), 0.0, 1.1), 1.8);\n" \
"    d = max(d, textureLod(u_sunmask, vec3(q / 3.0 + 0.5, u_treebend[i].z), 1.6 + 2.0 * u_cloudy).r * (1.0 - 0.65 * smoothstep(0.02, 0.10, up)));\n" \
"  }\n" \
"  return d * (1.0 - 0.55 * u_cloudy);\n" \
"}\n"
