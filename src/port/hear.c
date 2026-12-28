/* hear.c: each player hears what the other one does, when both are in the same place.
 * A game plays the sounds of its own player only. What he does is told to the other game: the numbers of
 * the original's sounds, and his steps by what he walks on. On one computer his own window is heard, so
 * nothing is told unless that window is silent. */
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include "link.h"
#include "steps.h"
extern int port_coopsound;
enum { GAME, STEP, CRUNCH, ANIMAL };
typedef struct { u16 kind, what; u32 run; } heard_t;
#define MOST 16
static heard_t todo[MOST], play[MOST]; static int ntodo, nplay; static SDL_SpinLock lock;       /* the steps come from the thread that mixes the sound */
void f_8001fabc_orig(void); void snow_his(int sandy, int run);
static int say(void) { static int on = -1; if (on < 0) on = getenv("HMBTN_PLAYLOG") != 0; return on; }
static int wanted(void) { static int always = -1; if (always < 0) always = getenv("HMBTN_HEAR") != 0; return always || link_is_far() || !port_coopsound; }
static int together(void) { float p[3]; int f; return link_live() && link_him(p, &f); }
static void tell(int kind, int what, int run) {
    if (!link_role || !link_live()) return;
    SDL_AtomicLock(&lock); if (ntodo < MOST) todo[ntodo++] = (heard_t){ (u16)kind, (u16)what, (u32)run }; SDL_AtomicUnlock(&lock);
}
/* which of the game's sounds are his doing: where it was asked from. Menus, talk and scenes are not. */
static int his_doing(u32 from) { return (from >= 0x800C4F44u && from < 0x800CE000u) || (from >= 0x80106F20u && from < 0x80107044u) || (from >= 0x8011FFA8u && from < 0x80121000u); }
/* the animals: both games have them, so it can be that both let the same one be heard */
static int an_animal(u32 from) { return (from >= 0x800D4E00u && from < 0x800D5700u) || (from >= 0x800E2C00u && from < 0x800E3500u) || (from >= 0x80109A00u && from < 0x8010AB00u) || (from >= 0x80110118u && from < 0x80110400u); }
static u32 here_[0x50], there_[0x50];           /* when this sound of an animal was last heard: from my game, from his */
int hear_game(int id, u32 from) {               /* 0: not to be played, his game has just let it be heard */
    if (his_doing(from)) tell(GAME, id, 0);
    else if (an_animal(from) && id > 0 && id < 0x50) { if (there_[id] && vblank_count - there_[id] < 30) return 0; here_[id] = vblank_count; tell(ANIMAL, id, 0); }
    return 1;
}
void hear_step(int ground, int run) { tell(STEP, ground, run); }
void hear_crunch(int sandy, int run) { tell(CRUNCH, sandy, run); }
void hear_take(const u8 *p, u32 n) {
    u32 i; if (n % sizeof *play || n > sizeof play || !together()) return;
    for (i = 0; i < n / sizeof *play && nplay < MOST; i++) { heard_t h; memcpy(&h, p + i * sizeof h, sizeof h); if (h.kind <= ANIMAL && h.what < (h.kind == GAME || h.kind == ANIMAL ? 0x50 : 16)) play[nplay++] = h; }
}
static void game(int id) { cpu_t keep = cpu; SP -= 32; A0 = (u32)id; f_8001fabc_orig(); cpu = keep; }
void hear_frame(void) {         /* every picture */
    heard_t t[MOST]; int n, i;
    SDL_AtomicLock(&lock); n = ntodo; memcpy(t, todo, sizeof t); ntodo = 0; SDL_AtomicUnlock(&lock);
    if (n && wanted() && together()) link_post(L_SOUND, t, (u32)n * sizeof *t);
    for (i = 0; i < nplay && i < 6; i++) {      /* after a gap in the line not all of it at once */
        const heard_t *h = &play[i]; if (say()) rt_log("heard: his %s %d, blank %u\n", h->kind == GAME ? "sound" : h->kind == ANIMAL ? "animal" : h->kind == STEP ? "step on" : "step in snow or sand", h->what, vblank_count);
        if (h->kind == ANIMAL) { if (!here_[h->what] || vblank_count - here_[h->what] >= 30) { there_[h->what] = vblank_count; game(h->what); } }
        else if (h->kind == GAME) game(h->what); else if (h->kind == STEP) { if (!steps_his(h->what, (int)h->run)) game(0x48); } else snow_his(h->what, (int)h->run);
    }
    nplay = 0;
}
