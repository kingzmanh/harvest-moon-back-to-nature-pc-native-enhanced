/* A pool of worker threads for work split by rows (the 3x renderer's large
 * polygons, the picture enlargement): par_rows() hands out bands of rows to
 * every core and returns when all are done. */
#include <SDL.h>
#include "port.h"

#define MAXT 32
#define BAND 8

static SDL_Thread *th[MAXT];
static SDL_sem *go, *done;
static int nthreads;
static rows_fn job_fn;
static void *job_ctx;
static int job_end;
static SDL_atomic_t next_row, busy;

static void work(void) {
    for (;;) {
        int y = SDL_AtomicAdd(&next_row, BAND);
        if (y >= job_end) break;
        job_fn(job_ctx, y, y + BAND < job_end ? y + BAND : job_end);
    }
}

static int SDLCALL worker(void *arg) {
    (void)arg;
    for (;;) {
        SDL_SemWait(go);
        work();
        if (SDL_AtomicAdd(&busy, -1) == 1) SDL_SemPost(done);
    }
    return 0;
}

static void pool_init(void) {
    int i;
    nthreads = SDL_GetCPUCount() / 2 - 1;
    if (nthreads > 5) nthreads = 5;      /* more only wait for each other */
    if (nthreads > MAXT) nthreads = MAXT;
    if (nthreads < 0) nthreads = 0;
    go = SDL_CreateSemaphore(0);
    done = SDL_CreateSemaphore(0);
    for (i = 0; i < nthreads; i++) th[i] = SDL_CreateThread(worker, "rows", 0);
}

void par_rows(rows_fn fn, void *ctx, int y0, int y1) {
    int i;
    if (y1 <= y0) return;
    if (!go) pool_init();
    if (nthreads == 0 || y1 - y0 <= BAND) { fn(ctx, y0, y1); return; }
    job_fn = fn; job_ctx = ctx; job_end = y1;
    SDL_AtomicSet(&next_row, y0);
    SDL_AtomicSet(&busy, nthreads);
    for (i = 0; i < nthreads; i++) SDL_SemPost(go);
    work();
    SDL_SemWait(done);
}
