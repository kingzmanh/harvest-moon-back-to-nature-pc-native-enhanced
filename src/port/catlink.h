/* One cat in two games (part of cat.c). One of the two games leads her: the one whose player was with her first, or
 * the one who has touched her last. The other game shows what it is told, every picture. When the leader goes
 * away, whoever is still with her leads on. How well she knows them, the bowls, the basket and her settings
 * belong to both. */
typedef struct {
    u32 turn, steps, heard; int own, here, at, ncat, held, drives, heart, purrs; float loud;       /* turn: how often she has changed hands; here: where he is, 1 the farm, 2 the house; at: where c is */
    int val[17]; u32 ver[17]; float eye[17]; cat_t c;
} catmsg_t;
extern int link_role, port_coopsound; void share_touch(int end); void coop_bath(void); int share_led(int i); int link_live(void); int link_him(float *p, int *facing); void link_cat(const void *p, u32 n);
int wings_tell(void *to, int most); void wings_hear(const void *from, int n);

static u32 way_at;
int link_is_far(void);
static catmsg_t his; static int own, his_new, drop_it, his_faces, cat_at; static u32 turn_, steps_n, heard_, his_steps, his_froze; static view_t his_eye; static float heard_loud; static int heard_purrs;
static float him[3], him_moves; static int him_here;       /* the other player, when he is where I am */
static int *const BOTH[17] = { &tie.fed, &tie.strokes, &tie.fed_on, &tie.stroked_on, &tie.food, &tie.inner, &tie.basket, &at_home, &by_door, &port_cat, &port_catcoat, &port_catshape, &port_catplays, &port_cathouse, &port_catbasket, &port_catinner, &port_catdog };
static int known_[17]; static u32 ver_[17];
static void changed(void) { int k; for (k = 0; k < 17; k++) if (*BOTH[k] != known_[k]) { known_[k] = *BOTH[k]; ver_[k]++; } }
static int his_lead(void) { return his.own && (his.turn > turn_ || (his.turn == turn_ && link_role == 2)); }
static int elsewhere(void) { return link_live() && !him_here && his.here && his.ncat; }        /* she is with him, and I am not */
#define HE_HOLDS (him_here && his.held && !own)
#define IN_HAND (held || HE_HOLDS)

static float near_man(float x, float z) {       /* how near is one of them to that place */
    float d = hypotf(x - hero[0], z - hero[2]); if (him_here) d = fminf(d, fminf(hypotf(x - him[0], z - him[2]), hypotf(x - me_[0], z - me_[2]))); return d;
}
static void pals_end(float wait);
static void lead(void) {        /* she is mine to move from now on */
    cat_t *c = &cat[0]; if (own) return; if (his_lead() && his.at == cat_at && ncat) *c = his.c;
    turn_ = (his.turn > turn_ ? his.turn : turn_) + 1; own = 1; way_at = 0; if (c->state == PLAYS) { c->up = 0; c->state = SITS; c->act = 2; } if (getenv("HMBTN_CATLOG")) { float q[3]; int f; rt_log("cat: mine now, turn %u, blank %u; he is here %d %d, live %d, his %u %d\n", turn_, vblank_count, link_him(q, &f), his.here, link_live(), his.turn, his.own); }
}
static void print_(const cat_t *c);
static void adopt(void) {       /* as he sees her */
    int half = (int)(cat[0].beat * 2), had = ncat; if (!his_new) return; his_new = 0; if (!his_lead() || his.at != cat_at) return;
    if (!his.ncat) { ncat = 0; return; } cat[0] = his.c; ncat = 1; if (had && cat[0].state == WALKS && (int)(cat[0].beat * 2) != half) print_(&cat[0]);
}
void cat_join(void) {           /* a farm starts */
    int k; memset(&his, 0, sizeof his); his_new = drop_it = him_here = 0; if (link_role == 2) { own = 0; turn_ = 0; } else { own = 1; turn_++; }
    for (k = 0; k < 17; k++) { known_[k] = *BOTH[k]; ver_[k] = link_role == 2 ? 0 : ver_[k] + 1; }
}
void cat_alone(void) { memset(&his, 0, sizeof his); his_new = him_here = 0; }          /* he has gone */
int cat_dog(void) { return !link_live() ? 0 : pals_lead() ? 1 : his.drives ? -1 : 0; }        /* who moves the dog: 1 I do, because she plays with it, -1 he does, 0 as always */
void cat_call(void) { if (link_live() && !own && his.drives && him_here) lead(); }        /* he calls the dog away from her */
static int place_now(void) { return yard() ? 1 : cat_inside() ? 2 : 0; }
static int not_yet(void) { static u32 from, last; float q[3]; int f; if (!link_him(q, &f) || his.here) { last = 0; return 0; } if (vblank_count - last > 30) from = vblank_count; last = vblank_count; return vblank_count - from < 120; }      /* he has just come here too: his cat counts */
void cat_tell(void) {
    static union { catmsg_t m; u8 b[sizeof(catmsg_t) + 20000]; } u; catmsg_t *m = &u.m; int k, n = 0; changed(); memset(m, 0, sizeof *m);
    m->here = place_now(); if (held) { memcpy(cat[0].p, me_, 12); cat[0].state = SITS; cat[0].act = 3; }
    m->turn = turn_; m->steps = steps_n; m->own = own; m->at = cat_at; m->ncat = m->here ? ncat : 0; m->held = held; m->drives = pals_lead(); m->heart = heart && vblank_count - heart < 150; m->heard = heard_; m->purrs = heard_purrs; m->loud = heard_loud; m->c = cat[0];
    memcpy(m->eye, eye.m, 36); memcpy(m->eye + 9, eye.t, 12); m->eye[12] = eye.h; m->eye[13] = eye.x1; m->eye[14] = eye.x2; m->eye[15] = eye.y1; m->eye[16] = eye.y2;
    for (k = 0; k < 17; k++) { m->val[k] = *BOTH[k]; m->ver[k] = ver_[k]; }
    if (own && m->here == 1 && him_here) n = wings_tell(m + 1, 20000);
    link_cat(&u, (u32)(sizeof *m + (size_t)n));
}
void cat_hear(const u8 *p, u32 n) {
    static u32 last; int k; if (n < sizeof his) return; changed(); last = his.heard; memcpy(&his, p, sizeof his); his_new = 1;
    his.here = guard_int(his.here, 0, 2); his.ncat = guard_int(his.ncat, 0, 1); guard_floats(his.eye, sizeof his.eye, 1e7f); guard_floats(&his.loud, 4, 4); guard_floats(&his.c, (u32)((char *)&his.c.dir - (char *)&his.c), 1e6f);
    his.c.dir = guard_int(his.c.dir, 0, 3); his.c.state = guard_int(his.c.state, 0, COMES_IN); his.c.pic = guard_int(his.c.pic, 0, CAT_PICS - 1); his.c.coat = guard_int(his.c.coat, 0, 3); his.c.prey = guard_int(his.c.prey, -1, 255);
    for (k = 0; k < 17; k++) his.val[k] = guard_int(his.val[k], k == 10 || k < 9 ? -1 : 0, k < 9 ? 1 << 24 : k == 10 ? 3 : 1);
    for (k = 0; k < 17; k++) if (his.ver[k] > ver_[k] || (link_role == 2 && his.ver[k] == ver_[k] && his.val[k] != known_[k])) { *BOTH[k] = known_[k] = his.val[k]; ver_[k] = his.ver[k]; }
    if (his.steps != his_steps) { his_steps = his.steps; his_froze = 0; } else his_froze++;
    memcpy(his_eye.m, his.eye, 36); memcpy(his_eye.t, his.eye + 9, 12); his_eye.h = his.eye[12]; his_eye.x1 = his.eye[13]; his_eye.x2 = his.eye[14]; his_eye.y1 = his.eye[15]; his_eye.y2 = his.eye[16];
    if (own && his_lead() && his.here && his.here == place_now()) { own = 0; if (held) drop_it = 1; pals_end(20); if (getenv("HMBTN_CATLOG")) rt_log("cat: his now, turn %u, blank %u\n", his.turn, vblank_count); }
    if (n > sizeof his && !own && his_lead() && place_now() == 1) wings_hear(p + sizeof his, (int)(n - sizeof his));
    if (link_role && (link_is_far() || getenv("HMBTN_HEAR") || (link_role == 1 && !port_coopsound)) && his.heard != last && his.here && his.here == place_now()) { u32 h = heard_; sounds(his.purrs, his.c.p, his.loud); heard_ = h; }      /* his window is silent: she is heard here */
}
