/* The crops. The game shows each as a small picture, a new one for every stage; here
 * each stage is a plant with the kind, the shape and the size of that picture (see
 * tools/crops.py, which makes assets/field_crops.hmc), and so is what is left of it when its
 * season is over. They sway in the wind of the grass, give way to the player who walks
 * past, throw their own shadows and get wet. What stands where is read from the game's
 * field at every picture, so what is sown, grown, picked or blown away changes at once.
 * Without the file the game keeps its own pictures. */
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include "dew.h"
#include "wet.h"
#include "crops.h"
#include "wind.h"
#include "sun.h"

int port_crops = 1;
#define SEASON   0x80070CF2u        /* 0 spring .. 3 winter */
#define FIELD    0x80071DFCu        /* 25 rows of 45 squares, 8 bytes each: first what is on it, at 4 how far it has grown */
#define HERO     0x80071B00u        /* where the player stands: x, y, z */
#define GLASS    0x80074124u        /* the greenhouse: 7 rows of 7, the same bytes */
#define ROWS 25
#define COLS 45
#define SQUARE 400
#define FOOT 5.0f                   /* the game puts the middle of a picture on a point 100 over the ground; so many dots below that the plant begins */

typedef struct { u16 code; u8 stage, dry; u32 first, count, none; } model_t;
typedef struct { float x, y, z, size, yaw, own, near_, bright; } plant_t;     /* own: a number of its own */
static model_t *model; static int nmodel; static short which[0x180][6];      /* which model: stages 1..4; 5: dry */
static plant_t plant[ROWS * COLS]; static struct { int from, n; } batch[256]; static int nseen;
static GLuint prog, dprog, sprog, vao, vbo, ibo, ebo;

static int load(void) {
    char path[600]; char *base = SDL_GetBasePath(); FILE *f; u8 *b = 0; long n; u32 i, k, nv, ni; const u8 *p;
    snprintf(path, sizeof path, "%sassets/%s", base ? base : "", getenv("HMBTN_CROPFILE") ? getenv("HMBTN_CROPFILE") : "field_crops.hmc");      /* tests: another file with crops */ SDL_free(base);
    if (!(f = fopen(path, "rb"))) { rt_log("crops: no %s\n", path); return 0; }
    fseek(f, 0, SEEK_END); n = ftell(f); rewind(f); b = malloc((size_t)n + 1);
    if (!b || n < 16 || fread(b, 1, (size_t)n, f) != (size_t)n || memcmp(b, "HMC1", 4)) { free(b); fclose(f); return 0; }
    fclose(f); memcpy(&k, b + 4, 4); if (k > 256 || 8 + (long)k * 16 + 8 > n) { free(b); return 0; }
    model = malloc(sizeof *model * k); memcpy(model, b + 8, sizeof *model * k); nmodel = (int)k; p = b + 8 + k * 16; memcpy(&nv, p, 4); memcpy(&ni, p + 4, 4); p += 8;
    if ((long)(p - b) + (long)nv * 20 + (long)ni * 4 > n) { free(b); nmodel = 0; return 0; }
    memset(which, -1, sizeof which); for (i = 0; i < k; i++) if (model[i].code < 0x180 && model[i].stage < 5) which[model[i].code][model[i].dry ? 5 : model[i].stage] = (short)i;
    gl.GenVertexArrays(1, &vao); gl.GenBuffers(1, &vbo); gl.GenBuffers(1, &ibo); gl.GenBuffers(1, &ebo); gl.BindVertexArray(vao);
    gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo); gl.BufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)ni * 4, p + nv * 20, GL_STATIC_DRAW);
    gl.BindBuffer(GL_ARRAY_BUFFER, vbo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)nv * 20, p, GL_STATIC_DRAW);
    gl.VertexAttribPointer(0, 3, GL_SHORT, 0, 20, (void *)0); gl.VertexAttribPointer(1, 1, GL_UNSIGNED_SHORT, 1, 20, (void *)6); gl.VertexAttribPointer(2, 4, GL_BYTE, 0, 20, (void *)8);
    gl.VertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, 1, 20, (void *)12); gl.VertexAttribPointer(4, 4, GL_UNSIGNED_BYTE, 1, 20, (void *)16);
    gl.BindBuffer(GL_ARRAY_BUFFER, ibo);
    for (i = 0; i < 2; i++) { gl.VertexAttribPointer(5 + i, 4, GL_FLOAT, 0, sizeof *plant, (void *)(size_t)(i * 16)); gl.VertexAttribDivisor(5 + i, 1); }
    for (i = 0; i < 7; i++) gl.EnableVertexAttribArray(i);
    rt_log("crops: %d plants, %u triangles\n", nmodel, ni / 3); free(b); return 1;
}
#include "plantgl.h"

static int init(void) {
    static int done; if (done) return done > 0;
    done = -1; if (!load()) return 0;
    prog = glr_program(VS, FS, "crops"); dprog = glr_program(DVS, DFS, "crops and sun"); sprog = glr_program(SVS, SFS, "under crops"); if (!prog || !dprog || !sprog) return 0;
    done = 1; return 1;
}
static int house;       /* the game drew its greenhouse a moment ago */
int crops_ready(void) { return gpu_gl && port_crops && ((on_farm() && (RD16(SEASON) & 3) != 3) || house) && init(); }
static int any_kind(u32 code, u32 stage) { return code >= 0x22 && code < 0x180 && stage && stage < 5 ? which[code][stage] : -1; }      /* in the greenhouse everything grows all year */
/* the game draws the plants of the greenhouse in one go: those of ours it does not see for as long as that takes */
OVL_HOOK(11, 800d9f1c, greenhouse_draw) {
    u8 kept[49]; int i, ours = gpu_gl && port_crops && init(); static int filled;
    if (!filled && getenv("HMBTN_GLASS")) for (filled = 1, i = 0; i < 49; i++) { static const u16 c[] = { 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x2B, 0x2C, 0x2D, 0x2E, 0x2F, 0x30, 0x31, 0x32, 0x34, 0x35, 0x178, 0x179 }; u16 q = c[i * 5 % 21]; WR16(GLASS + (u32)i * 8, i % 7 < 2 ? 0x168 + i % 4 : q); WR16(GLASS + (u32)i * 8 + 2, i % 7 < 2 ? 0x168 + i % 4 : 0x168 + (i / 7 & 1)); for (kept[0] = 4; kept[0] && any_kind(q, kept[0]) < 0; kept[0]--) { } WR8(GLASS + (u32)i * 8 + 4, kept[0]); }     /* tests: full of ripe plants */
    if (ours) { if (!house) rt_log("crops: the greenhouse\n"); house = 4; }
    for (i = 0; i < 49; i++) { u32 a = GLASS + (u32)i * 8; kept[i] = RD8(a + 4); if (ours && any_kind(RD16(a), kept[i]) >= 0) WR8(a + 4, 0); }
    o11_800d9f1c_orig();
    for (i = 0; i < 49; i++) WR8(GLASS + (u32)i * 8 + 4, kept[i]);
}
static int kind_of(u32 code, u32 stage) {        /* as the game chooses its pictures: this season's crops by how far they are, last season's are dry */
    static const u16 now[3][8] = { { 0x22, 0x23, 0x24, 0x25, 0x26, 0x31, 0x34 }, { 0x27, 0x28, 0x29, 0x2A, 0x2B, 0x32, 0x35 }, { 0x2C, 0x2D, 0x2E, 0x2F, 0x30, 0x178, 0x179 } };
    int s = RD16(SEASON) & 3, i; if (s == 3 || !stage || code >= 0x180) return -1;
    for (i = 0; i < 7; i++) { if (now[s][i] == code) return stage < 5 ? which[code][stage] : -1; if (s && now[s - 1][i] == code) return which[code][5]; }
    return -1;
}
int crops_take(u32 code, u32 stage) { return !house && ((code >= 0x22 && code <= 0x35) || code == 0x178 || code == 0x179) && crops_ready() && kind_of(code, stage) >= 0; }
static u32 dice(u32 a, u32 b) { u32 h = a * 0x9E3779B1u ^ (b + 0x3C6EF372u) * 0x85EBCA6Bu; h ^= h >> 15; h *= 0xC2B2AE35u; h ^= h >> 13; h *= 0x27D4EB2Fu; return h ^ h >> 16; }

int crops_step(const view_t *v) {
    static plant_t all[ROWS * COLS]; static short kind[ROWS * COLS]; int c, r, i, j, n = 0; float eye[3], yaw = atan2f(v->m[2], v->m[0]);
    int rows = house ? 7 : ROWS, cols = house ? 7 : COLS; nseen = 0; if (!crops_ready()) return 0;
    for (i = 0; i < 3; i++) eye[i] = -(v->back[i] * v->t[0] + v->back[3 + i] * v->t[1] + v->back[6 + i] * v->t[2]);
    memset(batch, 0, sizeof batch);
    for (r = 0; r < rows; r++) for (c = 0; c < cols; c++) {
        u32 a = (house ? GLASS : FIELD) + (u32)(r * cols + c) * 8, code = RD16(a), h; int k; float X, Y, Z, x, y, s[3], d[3], q; plant_t *p = &all[n];
        if (code < 0x22 || code > 0x179 || (k = house ? any_kind(code, RD8(a + 4)) : kind_of(code, RD8(a + 4))) < 0) continue;
        X = (float)(c * SQUARE - (house ? 1250 : 4050)); Z = (float)((house ? 850 : 1250) - r * SQUARE); q = v->m[6] * X - v->m[7] * 100 + v->m[8] * Z + v->t[2]; if (q < v->h * 0.5f) continue;
        x = v->ox + (v->m[0] * X - v->m[1] * 100 + v->m[2] * Z + v->t[0]) * v->h / q; y = v->oy + (v->m[3] * X - v->m[4] * 100 + v->m[5] * Z + v->t[1]) * v->h / q;
        if (x < v->x1 - 100 || x > v->x2 + 100 || y < v->y1 - 80 || y > v->y2 + 80) continue;        /* a little beside the picture too: their shadows */
        s[0] = x - v->ox; s[1] = y + FOOT - v->oy; s[2] = v->h; for (j = 0; j < 3; j++) d[j] = v->back[j] * s[0] + v->back[3 + j] * s[1] + v->back[6 + j] * s[2];
        Y = house ? 0 : land_height(X, Z, 0); if (fabsf(Y) > 60) Y = 0;
        if (d[1] < 1e-3f) continue;
        q = (Y - eye[1]) / d[1]; h = dice((u32)c, (u32)r); p->x = eye[0] + d[0] * q; p->y = Y; p->z = eye[2] + d[2] * q; p->own = (h & 255) / 255.0f;
        p->size = q * (0.96f + 0.08f * ((h >> 8 & 255) / 255.0f)); p->yaw = yaw + 0.10f * ((h >> 16 & 255) / 127.5f - 1);
        p->near_ = q * (RD8(a + 4) < 2 && !model[k].dry ? 12.0f : 19.0f); p->bright = RD8(a + 4) < 2 && !model[k].dry ? 0.65f : 1; kind[n++] = (short)k; batch[k].n++;
    }
    for (i = j = 0; i < nmodel; i++) { batch[i].from = j; j += batch[i].n; batch[i].n = 0; }
    for (i = 0; i < n; i++) { int k = kind[i]; plant[batch[k].from + batch[k].n++] = all[i]; }
    nseen = n; if (n) { gl.BindBuffer(GL_ARRAY_BUFFER, ibo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *plant * n, plant, GL_STREAM_DRAW); }
    return n;
}
int crops_at(float x, float z, float r) {
    int c = (int)floorf((x + 4250) / SQUARE), q = (int)floorf((1450 - z) / SQUARE); u32 a = FIELD + (u32)(q * COLS + c) * 8; (void)r;
    return on_farm() && c >= 0 && q >= 0 && c < COLS && q < ROWS && crops_take(RD16(a), RD8(a + 4));
}
static void all_of_them(GLuint p) {
    int i; wind_uniforms(p); if (house) gl.Uniform4f(gl.GetUniformLocation(p, "u_wind"), wind_dir[0], wind_dir[1], 0.06f, (vblank_count % 1000000) / 60.0f);      /* hardly a breath in there */ gl.Uniform4f(gl.GetUniformLocation(p, "u_man"), (float)(s32)RD32(HERO), 0, (float)(s32)RD32(HERO + 8), 0); gl.BindVertexArray(vao);
    for (i = 0; i < nmodel; i++) if (batch[i].n) gl.DrawElementsInstancedBaseInstance(GL_TRIANGLES, (GLsizei)model[i].count, GL_UNSIGNED_INT, (void *)((size_t)model[i].first * 4), batch[i].n, (GLuint)batch[i].from);
}
void crops_sunpass(const float *m) { if (nseen) { gl.UseProgram(dprog); gl.Uniform4fv(gl.GetUniformLocation(dprog, "u_sunm"), 3, m); all_of_them(dprog); } }
void crops_draw(const view_t *v, int sunny, int trees, int rain) {
    static const float still[3] = { -0.60f, -0.75f, -0.28f }; const float *s = sunny ? sun_dir : still; int i; GLuint p[2]; float eye[3];
    if (!nseen) return;
    for (i = 0; i < 3; i++) eye[i] = -(v->back[i] * v->t[0] + v->back[3 + i] * v->t[1] + v->back[6 + i] * v->t[2]);
    p[0] = sprog; p[1] = prog;
    gl.Viewport(-v->x1 * v->s, -v->y1 * v->s, 1024 * v->s, 512 * v->s); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL);
    for (i = 0; i < 2; i++) { gl.UseProgram(p[i]); gl.UniformMatrix3fv(gl.GetUniformLocation(p[i], "u_r"), 1, 1, v->m); gl.Uniform3f(gl.GetUniformLocation(p[i], "u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(gl.GetUniformLocation(p[i], "u_p"), v->ox, v->oy, v->h); }
    gl.UseProgram(sprog); gl.BindVertexArray(vao); gl.Enable(GL_BLEND); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_ZERO, GL_SRC_COLOR, GL_ZERO, GL_ONE); gl.DepthMask(0); gl.DrawArraysInstancedBaseInstance(GL_TRIANGLE_STRIP, 0, 4, nseen, 0); gl.Disable(GL_BLEND); gl.DepthMask(1);
    gl.UseProgram(prog); gl.Uniform3f(gl.GetUniformLocation(prog, "u_eye"), eye[0], eye[1], eye[2]);
    if (sunny) sun_uniforms(prog); else gl.Uniform4f(gl.GetUniformLocation(prog, "u_sunk"), 0, 1, 1, 1);
    if (trees && !sunny) tree_shadow_uniforms(prog); else gl.Uniform1i(gl.GetUniformLocation(prog, "u_trees"), 0);
    gl.Uniform3f(gl.GetUniformLocation(prog, "u_sunny"), s[0], s[1], s[2]); gl.Uniform4f(gl.GetUniformLocation(prog, "u_day"), rain ? 1.0f : fmaxf(wet_plants(), dew_plants()), 11.6f / v->s, 0, 0);
    gl.Uniform1i(gl.GetUniformLocation(prog, "u_shadows"), sunny ? 0 : glr_nshadow); if (!sunny && glr_nshadow) gl.Uniform4fv(gl.GetUniformLocation(prog, "u_shadow"), glr_nshadow, glr_shadow[0]);
    all_of_them(prog);
    if (house) house--;
}
