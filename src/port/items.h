/* items.h: what the game has lying about on the mountain: the same things as on the field, each at a place of its own */
#include "tree.h"
typedef struct { int code; float x, y, z; } item_t;     /* the point that it shows the picture at is 100 above it */
int  items_here(const item_t **list);
/* Which thing is this, if it is the picture of what he carries, shows or throws? Its code, or 0; broken: the picture of
 * it falling apart; foot: the dot under the middle of it. The same thing has other pictures from a box than from the field. */
void hand_known(int id, int w, int h, float x, float y);
int  hand_foot(int id, s16 *foot);
int  hand_code(const glr_vtx_t *v, const glr_prim_t *p, int *broken, float *foot);
/* the dot of the picture that belongs on that point, the dot where the thing stands; gives the place on the ground there */
int  item_lie(const view_t *v, const item_t *it, const float *pin, const float *foot, const float *eye, float *at, float *dot);
