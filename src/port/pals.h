/* The cat and the dog (part of cat.c). Now and then, on a dry day, she goes and looks for the dog. They
 * greet each other, chase each other a few times - now she runs and it comes after her, now the other
 * way round -, it rolls on its back and she boxes at it, and sometimes they lie down side by side.
 * The dog stays the game's own: only as long as they play it is moved from here, and as soon as the
 * game wants something of it (he calls it, lifts it, throws the ball) it is the game's again. */
#define DOG 0x800759E4u
#define DOG_FACES (DOG + 0x22)
#define DOG_POSE (DOG + 0x24)
#define DOG_TASK (DOG + 0x26)
#define DOG_AREA (DOG + 0x30)
#define DOG_FLAGS (DOG + 0x34)
#define DOG_AT (DOG + 0x38)
#define DOG_SPEED (DOG + 0x48)
#define D_BUSY (1u << 10 | 1u << 13 | 1u << 17 | 1u << 24)       /* a scene, he goes somewhere, he is carried, he jumps */
enum { D_STANDS = 0, D_WAGS = 5, D_SLEEPS = 2, D_RUNS = 4, D_SCRATCHES = 6, D_SITS = 7, D_LIES = 9, D_ROLLS = 10 };       /* the game's pictures of the dog */
enum { APART, SEEKS, GREET, CHASE, FACE, ROLLS, BESIDE, NAPS, WAKE };
#define ROAD 2048
#define NOSE (RD32(DOG_FLAGS) & 1u << 15 ? 205 : 160)       /* so far apart they stand when they greet: the grown dog is larger */
static struct { int on, drives, taken, rounds, lead, dir, pose, bark; int stuck, tries, turned, same; float t, wait, beat, d[2], home[2], v, turn, spot[2]; u32 seen, alive; } pal = { .wait = 25 };       /* d, dir: where the dog is, which way it looks (as WAY); lead: who runs ahead, 0 she, 1 the dog */
static struct { float x, z, l; } road[ROAD]; static int nroad; static float behind;       /* where the first one ran; how far on it the second one is */
static int pal_log(void) { static int on = -1; if (on < 0) on = getenv("HMBTN_PALLOG") != 0; return on; }
static int pals_dog(float x, float z) { return pal.drives && hypotf(x - pal.d[0], z - pal.d[1]) < 75; }
static void pals_end(float wait) { static const char *const WHAT[] = { "", "seeks", "greet", "chase", "face", "rolls", "beside", "naps", "wake" }; if (pal.on && pal_log()) rt_log("pals: over at %u after %s, again in %.0f\n", vblank_count, WHAT[pal.on], wait); pal.on = APART; pal.drives = 0; pal.wait = wait; }
static float pal_again(void) { float a = AMT(PALS); return a <= 0 ? 60 : among(55, 120) / a; }

/* once in every step of the game: is the dog the game's, or is it moved from here? */
void o11_80109310(void); void o11_80109188(void);
static int pals_drive_the_dog(void) {
    static const u8 FACES[4] = { 3, 2, 1, 0 }; u32 a0 = A0; int k; if (a0 != DOG) return 0;
    { static int grown; if (!grown && RD16(DOG) == 0x107 && vblank_count > 2700 && getenv("HMBTN_DOGGROWN")) { grown = 1; WR16(DOG, 0x106); WR32(DOG_FLAGS, RD32(DOG_FLAGS) | 1u << 15); o11_80109310(); A0 = a0; } }      /* tests */
    { static int put; float x, z; const char *s = getenv("HMBTN_DOGAT"); if (!put && s && vblank_count > 2700 && sscanf(s, "%f,%f", &x, &z) == 2) { put = 1; WR32(DOG_AT, (u32)(s32)x); WR32(DOG_AT + 8, (u32)(s32)z); } }
    pal.seen = vblank_count; if (!pal.drives) { pal.taken = 0; return 0; }
    { static int called; const char *s = getenv("HMBTN_DOGCALL"); if (s && !called && vblank_count >= (u32)atoi(s)) { A0 = DOG; A1 = 4; o11_80109188(); A0 = a0; called = V0 == 0 || vblank_count % 40; if ((s32)V0) called = 0; rt_log("pals: he calls the dog at %u, answer %d, task %d\n", vblank_count, (s32)V0, RD16(DOG_TASK)); } }      /* tests */
    if (held || !port_cat || !port_catdog || vblank_count - pal.alive > 120 || !RD16(DOG) || RD16(DOG_AREA) != RD16(AREA_PLACE) || RD32(DOG_FLAGS) & D_BUSY || (pal.taken && RD16(DOG_TASK))) { pals_end(pal_again()); pal.taken = 0; return 0; }
    if (!pal.taken) { pal.taken = 1; for (k = 0x26; k < 0x2E; k += 2) WR16(DOG + k, 0); WR32(DOG_FLAGS, RD32(DOG_FLAGS) & ~(1u << 11 | 1u << 14)); }
    if (pal.bark) { pal.bark = 0; A0 = 0x19; f_8001fabc(); A0 = a0; }
    WR16(DOG + 0x2C, 0); for (k = 0; k < 12; k += 4) WR32(DOG_SPEED + k, 0);
    WR32(DOG_AT, (u32)(s32)lrintf(pal.d[0])); WR32(DOG_AT + 8, (u32)(s32)lrintf(pal.d[1])); WR16(DOG_FACES, FACES[pal.dir & 3]); WR16(DOG_POSE, (u16)pal.pose); return 1;
}
static int dog_free(void) { u32 task = RD16(DOG_TASK); return RD16(DOG) && RD16(DOG_AREA) == RD16(AREA_PLACE) && !(RD32(DOG_FLAGS) & D_BUSY) && (task <= 1 || (task >= 8 && task <= 16) || task == 0x12) && vblank_count - pal.seen < 100; }
static int pal_day(void) { int t = RD16(0x80070CF8) * 60 + RD16(0x80070CFA); return port_catdog && RD8(0x8007AD00) == 0 && t >= 370 && t < 1140 && !held && AMT(PALS) > 0; }

/* the road the first one runs */
static void road_add(float x, float z) { float l = nroad ? road[nroad - 1].l + fabsf(x - road[nroad - 1].x) + fabsf(z - road[nroad - 1].z) : 0; if (nroad >= ROAD) return; road[nroad].x = x; road[nroad].z = z; road[nroad++].l = l; }
static float road_long(void) { return nroad ? road[nroad - 1].l : 0; }
static int road_at(float l, float *x, float *z) {       /* -> which way it goes there */
    int i = 1; float k, dx, dz; while (i < nroad - 1 && road[i].l < l) i++; if (nroad < 2) { *x = road[0].x; *z = road[0].z; return 0; }
    k = fminf(1, fmaxf(0, (l - road[i - 1].l) / fmaxf(road[i].l - road[i - 1].l, .01f))); dx = road[i].x - road[i - 1].x; dz = road[i].z - road[i - 1].z; *x = road[i - 1].x + dx * k; *z = road[i - 1].z + dz * k; return fabsf(dx) > fabsf(dz) ? (dx > 0 ? 0 : 2) : dz > 0 ? 1 : 3;
}
static void road_new(int swap) {        /* what lies between the two stays; turned round when the other one runs ahead now */
    static struct { float x, z; } k[ROAD]; int i, n = 0, f = 1; float x, z, end = road_long(); if (nroad < 2) return; road_at(behind, &x, &z); while (f < nroad && road[f].l <= behind) f++;
    k[n].x = x; k[n++].z = z; for (i = f; i < nroad; i++) { k[n].x = road[i].x; k[n++].z = road[i].z; } nroad = 0; (void)end;
    for (i = 0; i < n; i++) { int j = swap ? n - 1 - i : i; road_add(k[j].x, k[j].z); } behind = 0;
}
static void set_her(cat_t *c, float x, float z, int dir) {       /* she is there now, and has walked there */
    float s = fabsf(x - c->p[0]) + fabsf(z - c->p[2]); c->dir = dir; c->p[0] = x - WAY[dir][0] * s; c->p[2] = z - WAY[dir][1] * s; walk(c, s); c->p[0] = x; c->p[2] = z; c->p[1] = ground(x, z);
}
static int to_dog(const cat_t *c) { return toward(c, pal.d[0], pal.d[1]); }
static int to_her(const cat_t *c) { cat_t q = *c; q.p[0] = pal.d[0]; q.p[2] = pal.d[1]; return toward(&q, c->p[0], c->p[2]); }
static int there(cat_t *c, float x, float z, float s) {      /* a few steps, first the one way and then the other; 1: she is there */
    float dx = x - c->p[0], dz = z - c->p[2]; if (fabsf(dx) < 2 && fabsf(dz) < 2) return 1;
    { int a = fabsf(dx) >= 2 && (!(c->dir & 1) || fabsf(dz) < 2); c->dir = a ? (dx > 0 ? 0 : 2) : dz > 0 ? 1 : 3; walk(c, fminf(s, fabsf(a ? dx : dz))); c->state = WALKS; } return 0;
}
static void her_look(cat_t *c, int pic) { c->pic = pic; c->state = STANDS; c->act = 1; }
static void pal_go(int what, float t) { pal.on = what; pal.t = t; pal.beat = 0; if (pal_log()) rt_log("pals: %d at %u, %d rounds, the first %d, dog %.0f %.0f\n", what, vblank_count, pal.rounds, pal.lead, pal.d[0], pal.d[1]); }

static int by_him(float x, float z) { return hypotf(x - hero[0], z - hero[2]) < 330 && hypotf(x - hero[0], z - hero[2]) < hypotf(road[nroad - 1].x - hero[0], road[nroad - 1].z - hero[2]); }      /* they do not run round his legs */
static int runs_ahead(float s) {         /* one step of the first one; 0: it knows no way on */
    cat_t q; int i, to = -1; float best = 0; memset(&q, 0, sizeof q); if (nroad >= ROAD - 4) return 0; q.p[0] = road[nroad - 1].x; q.p[2] = road[nroad - 1].z; q.p[1] = ground(q.p[0], q.p[2]);
    { float u, w; q.dir = road_at(road_long(), &u, &w); }
    if ((pal.turn -= DT) < 0 || room(&q, q.dir, 130) < 60 || by_him(q.p[0] + WAY[q.dir][0] * 80, q.p[2] + WAY[q.dir][1] * 80)) {
        int was = q.dir;
        for (i = 0; i < 4; i++) {
            float r, x, z, w; if ((i ^ q.dir) == 2) continue; r = room(&q, i, 1080); { float d; for (d = 90; d < r; d += 90) if (by_him(q.p[0] + WAY[i][0] * d, q.p[2] + WAY[i][1] * d)) r = d - 90; } if (r < 115) continue;
            x = q.p[0] + WAY[i][0] * r * .6f; z = q.p[2] + WAY[i][1] * r * .6f; w = r * among(.35f, 1) * (i == q.dir ? .55f : pal.same >= 2 && ((i - q.dir) & 3) == pal.turned ? .15f : 1); { float h = hypotf(x - pal.home[0], z - pal.home[1]); if (h > 1000) w *= 1000 * 1000 / (h * h); } if (w > best) { best = w; to = i; }
        }
        if (to < 0) return 0; q.dir = to; if (to != was) { int side = (to - was) & 3; pal.same = side == pal.turned ? pal.same + 1 : 1; pal.turned = side; } pal.turn = among(.8f, 2.1f); if (best > 0) { float r = room(&q, to, 1080); pal.turn = fminf(pal.turn, (r - 60) / (pal.v + 1)); }
    }
    road_add(q.p[0] + WAY[q.dir][0] * s, q.p[2] + WAY[q.dir][1] * s); return 1;
}
static void at_road(cat_t *c, int who, float l) {      /* who: 0 she, 1 the dog */
    float x, z; int d = road_at(l, &x, &z); if (who) { pal.d[0] = x; pal.d[1] = z; pal.dir = d; pal.pose = D_RUNS; } else { c->dash = 1; set_her(c, x, z, d); c->state = WALKS; c->act = 1; }
}
static float wide(const cat_t *c, float x, float z) { int i, n = 0; float l = ground(x, z); (void)c; for (i = 0; i < 40; i++) { float a = i * 2.39996f, r = 110 * sqrtf(i + 1.0f); n += free_at(x + cosf(a) * r, z + sinf(a) * r, l); } return n / 40.0f; }      /* how much of the ground round here is free */
static void next_round(void) { int swap; if (pal.rounds-- <= 0) { pal_go(ROLLS, among(3.6f, 5)); return; } swap = pal.stuck || rnd() < .75f; pal.stuck = 0; if (swap) pal.lead ^= 1; road_new(swap); pal.v = 0; pal.turn = 0; pal_go(CHASE, among(3.5f, 6.5f)); }

/* 1: she is busy with the dog */
static int pals(cat_t *c) {
    float dd, s; int k, i; if (c != cat || inside) return 0; pal.alive = vblank_count;
    if (!pal.on) {
        { static int first; if (!first) { first = 1; if (getenv("HMBTN_PALWAIT")) pal.wait = (float)atof(getenv("HMBTN_PALWAIT")); } }      /* tests */
        if ((pal.wait -= DT) > 0) return 0; pal.wait = 4;
        if (!pal_day() || !dog_free() || tie.food || c->hurry > 0 || c->up > 0 || (c->state != STANDS && c->state != WALKS && c->state != SITS)) return 0;
        pal.d[0] = (float)(s32)RD32(DOG_AT); pal.d[1] = (float)(s32)RD32(DOG_AT + 8); if (!open_ground(pal.d[0], pal.d[1], ground(pal.d[0], pal.d[1])) || (!trust() && hypotf(pal.d[0] - hero[0], pal.d[1] - hero[2]) < 900)) return 0;
        if (wide(c, pal.d[0], pal.d[1]) < .55f && pal.tries++ < 6) return 0; pal.tries = 0;        /* no room to run: perhaps in a while, when it has gone on */
        way_to[0] = pal.d[0]; way_to[1] = pal.d[1]; way_at = 0; find_way(c); if (!cell_of(c->p[0], c->p[2], &i, &k) || !steps_[k][i]) { pal.wait = 9; return 0; }
        pal_go(SEEKS, 45); c->comes = 0;
    }
    pal.t -= DT; pal.beat += DT; c->nap = 0; c->dash = 0; c->hurry = 0; c->up = 0;
    if (!pal_day() || (pal.on != WAKE && tie.food) || (!pal.drives && !dog_free())) { if (pal_log()) rt_log("pals: task %d flags %x, day %d\n", RD16(DOG_TASK), RD32(DOG_FLAGS), pal_day()); pals_end(pal.on == SEEKS ? 9 : pal_again()); return 0; }
    if (pal.on != SEEKS && !pal.drives) { pals_end(pal_again()); return 0; }
    if (!pal.drives) { pal.d[0] = (float)(s32)RD32(DOG_AT); pal.d[1] = (float)(s32)RD32(DOG_AT + 8); }
    dd = hypotf(pal.d[0] - c->p[0], pal.d[1] - c->p[2]);
    switch (pal.on) {
    case SEEKS:
        if (pal.t < 0) { pals_end(25); return 0; }
        if (!pal.drives && dd < 620) { pal.drives = 1; pal.dir = to_her(c); pal.pose = D_SITS; }        /* it has seen her */
        if (pal.drives) { pal.dir = to_her(c); pal.pose = dd < 420 ? D_WAGS : D_SITS; }
        if (dd < 330 && pal.drives) {        /* the last steps: to before its nose */
            float best = 1e9f; k = -1; for (i = 0; i < 4; i++) { float x = pal.d[0] + WAY[i][0] * NOSE, z = pal.d[1] + WAY[i][1] * NOSE, d = hypotf(x - c->p[0], z - c->p[2]); if (d < best && open_ground(x, z, c->p[1])) { best = d; k = i; } }
            if (k < 0) { pals_end(30); return 0; } pal.spot[0] = pal.d[0] + WAY[k][0] * NOSE; pal.spot[1] = pal.d[1] + WAY[k][1] * NOSE; if (there(c, pal.spot[0], pal.spot[1], SPEED * DT * 1.3f)) { pal_go(GREET, among(2.2f, 3.4f)); if (rnd() < .6f) sounds(0, c->p, .45f); } return 1; }
        if (way_to[0] != pal.d[0] || way_to[1] != pal.d[1]) { if (vblank_count - way_at > 90 || !way_at) { way_to[0] = pal.d[0]; way_to[1] = pal.d[1]; way_at = 0; } } find_way(c);
        c->dash = 1; if (!follow(c, SPEED * DT * 2.1f)) { pals_end(20); return 0; } c->state = WALKS; c->act = 1; return 1;
    case GREET:         /* nose to nose */
        c->dir = to_dog(c); her_look(c, pal.t > 1.2f ? 6 : 15 + ((int)(pal.beat * 8) & 1)); pal.dir = to_her(c); pal.pose = D_WAGS;
        if (pal.t < 0) { pal.rounds = 2 + (int)(rnd() * 2.99f); pal.lead = rnd() < .6f ? 0 : 1; pal.home[0] = pal.d[0]; pal.home[1] = pal.d[1]; nroad = 0; if (pal.lead) { road_add(c->p[0], c->p[2]); road_add(pal.d[0], pal.d[1]); } else { road_add(pal.d[0], pal.d[1]); road_add(c->p[0], c->p[2]); } behind = 0; pal.bark = dd < 1e4f && hypotf(pal.d[0] - hero[0], pal.d[1] - hero[2]) < 1700; pal.rounds--; pal.v = 0; pal.turn = 0; pal.stuck = 0; if (pal_log()) rt_log("pals: free ground %.2f\n", wide(c, pal.d[0], pal.d[1])); if (wide(c, pal.d[0], pal.d[1]) < .45f) pal_go(ROLLS, among(3.6f, 5)); else pal_go(CHASE, among(3.5f, 6.5f)); }
        return 1;
    case CHASE: {
        float want = pal.t < 1.1f ? NOSE + 8 : 350, gap; pal.v += (450 + 60 * sinf(pal.beat * 2.3f) - pal.v) * .07f; s = pal.v * DT;
        if (!runs_ahead(s)) { if (pal.t > .9f) pal.t = .9f; if (road_long() - behind < NOSE + 35) { pal.stuck = 1; pal_go(FACE, among(.8f, 1.6f)); return 1; } }
        gap = road_long() - behind; behind += s * fminf(1.4f, fmaxf(0, 1 + (gap - want) / 160)); behind = fminf(behind, fmaxf(road_long() - NOSE, 0)); at_road(c, pal.lead, road_long()); at_road(c, !pal.lead, behind);
        if (pal.t < 0 && gap < NOSE + 35) pal_go(FACE, among(.8f, 1.6f)); return 1; }
    case FACE:          /* caught; a breath, and off again */
        c->dir = to_dog(c); her_look(c, 15 + ((int)(pal.beat * 7) & 1)); pal.dir = to_her(c); pal.pose = pal.lead ? D_LIES : D_WAGS; if (pal.t < 0) next_round(); return 1;
    case ROLLS:
        pal.dir = to_her(c); pal.pose = pal.beat < .5f || pal.t < .4f ? D_LIES : D_ROLLS; c->dir = to_dog(c); { float b = fmodf(pal.beat, 1.7f); her_look(c, b < 1.1f && pal.t > .3f ? ((int)(b * 7) & 1 ? 25 : 13) : 13); }
        if (pal.t < 0) {
            float best = 1e9f, side = NOSE * .58f; k = 0; for (i = 0; i < 4; i++) { float x = pal.d[0] + (i & 1 ? side : -side), z = pal.d[1] + (i & 1 ? side : -side), d = hypotf(x - c->p[0], z - c->p[2]); if (i < 2 && d < best && open_ground(x, z, c->p[1]) && open_ground(x, c->p[2], c->p[1])) { best = d; k = 1; pal.spot[0] = x; pal.spot[1] = z; } }
            if (k && (rnd() < .65f || getenv("HMBTN_PALNAP"))) pal_go(BESIDE, 6); else { pal_go(WAKE, 1.6f); pal.beat = 9; } }
        return 1;
    case BESIDE:        /* she lies down at its side */
        pal.dir = 3; pal.pose = pal.beat < 1.4f ? D_SITS : D_LIES; if (pal.t < 0) { pals_end(pal_again()); return 0; } if (there(c, pal.spot[0], pal.spot[1], SPEED * DT)) pal_go(NAPS, among(20, 38)); return 1;
    case NAPS:
        pal.pose = pal.beat < 1.2f ? D_LIES : D_SLEEPS; c->dir = 1; if (pal.beat < 1.0f) her_look(c, 13); else { her_look(c, 26 + ((int)(pal.beat * .55f) & 1)); c->nap = 1; } if (pal.t < 0) pal_go(WAKE, 2.4f); return 1;
    default:            /* and each goes its own way */
        pal.pose = pal.beat > 8 ? D_SITS : pal.beat < .6f ? D_LIES : D_SCRATCHES; her_look(c, pal.beat > 8 ? 13 : 24);
        if (pal.t < 0) { pals_end(pal_again()); c->state = STANDS; c->pic = 6; c->act = .3f; c->fun = among(20, 50); } return 1;
    }
}
