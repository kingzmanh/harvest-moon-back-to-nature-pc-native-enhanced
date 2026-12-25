/* The wild flowers, the mushrooms, the bamboo shoots, grapes and coloured grasses that one can pick up, and the vegetables and fruits of the field when he carries them. The game shows each as a small
 * picture, where it grows and in his hands; here each is a plant or a mushroom with the
 * shape, the size and the place of that picture (tools/wild.py and veg.py make assets/pick_ups.hmc; the
 * flowers are the same as those on the field). Which ones stand where is read from the
 * game's own lists (items.c), so one that he picks is gone at once. They sway in the wind
 * of the grass, give way to the player, throw shadows and get wet; one that he throws down
 * falls apart, as in the game. Without the file the game keeps its own pictures. */
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include "dew.h"
#include "wet.h"
#include "wild.h"
#include "items.h"
#include "wind.h"
#include "sun.h"
/* own.w 0: not in the ground. own.z then: in his hands, this far away, or below 0: falling apart for so many seconds */
#define PLANT_BEND "if (own.w < 0.01) b = 0.0; "
#define PLANT_DECL "uniform vec4 u_mid[24];\n"       /* the middle of every piece, how thick it is */
#define PLANT_MORE \
"  if (own.z < 0.0) {\n"        /* every leaf, every petal, every wedge of a hat for itself: it hops away, turns, falls, stays where it lands and is gone */ \
"    int i = min(int(at.z * 255.0 + 0.5), 23); float T = -own.z, id = float(i) * 1.7 + own.y * 40.0; vec4 r = fract(sin(vec4(id, id + 3.1, id + 7.7, id + 11.3)) * vec4(437.5, 291.7, 513.1, 367.9)); vec3 o = u_mid[i].xyz, m = vec3(o.x * c - o.z * s, o.y, o.x * s + o.z * c), a = q / root.w - m;\n" \
"    vec2 way = normalize(m.xz + (r.xy - 0.5) * 7.0 + 0.001); float up = 22.0 + 28.0 * r.z, G = 270.0, low = u_mid[i].w, land = (up + sqrt(up * up + 2.0 * G * max(m.y - low, 0.0))) / G, t1 = min(T, land), t2 = min(T, land + 0.12), run = t2 * (24.0 + 26.0 * r.w);\n" \
"    vec3 e = normalize(r.xyz - 0.5 + 0.01), to = vec3(m.x + way.x * run, max(m.y + up * t1 - 0.5 * G * t1 * t1, low), m.z + way.y * run); float w = t2 * (2.5 + 5.0 * r.y), C = cos(w), S = sin(w); a *= 1.0 - smoothstep(0.52, 0.78, T);\n" \
"    a = a * C + cross(e, a) * S + e * dot(e, a) * (1.0 - C); n = n * C + cross(e, n) * S + e * dot(e, n) * (1.0 - C); q = a + to; q.y = max(q.y, 0.1); q *= root.w;\n" \
"  }\n"
#define PLANT_DEPTH "  if (own.w < 0.01 && own.z > 0.0) gl_Position.z = 4.0 * v.z / (own.z + 0.02 * (v.z - (u_r * root.xyz + u_t).z));\n"
#define PLANT_HID "if (f_held > 0.5) hid = 0.0; "
#include "plantgl.h"

int port_wild = 1; extern int port_crops;
#define HERO 0x80071B00u
#define WILD 14                     /* so many of them grow wild (and the orange); the others are the vegetables and fruits of the field once he holds them */
#define MINED (WILD + 16)           /* from here on: what he finds in the mines */
#define KINDS (MINED + 10)
#define MOST 64
#define HANDS 4
#define GONE 0.80f                  /* so many seconds until the last piece is gone */
typedef struct { u16 code; u8 stage, dry; u32 first, count, none; } model_t;
typedef struct { float x, y, z, size, yaw, own, near_, whole; } thing_t;
/* the picture: its size and what it shows; the dot that the game puts on a point 100 over the ground; the dot where it stands; the picture of it falling apart */
static const struct { u16 code; u8 w, h; u32 sum; float pin[2], foot[2]; u8 bw, bh; u32 bsum; float round; } kind[KINDS] = {
    { 0x51, 24, 24, 0x875D63AFu, { 14.35f, 20.7f }, { 15.0f, 22.0f }, 32, 18, 0x30CABBA7u, 14 },
    { 0x52, 24, 22, 0xE92A1718u, { 11.35f, 15.7f }, { 12.0f, 20.0f }, 32, 20, 0x7B68BDBBu, 15 },
    { 0x53, 28, 22, 0x80BDE0FFu, { 15.35f, 17.7f }, { 15.0f, 20.7f }, 32, 19, 0x5972D7C9u, 14 },
    { 0x54, 28, 22, 0xCD328120u, { 15.35f, 17.7f }, { 15.0f, 20.7f }, 32, 19, 0xE9E7DD82u, 14 },
    { 0x55, 32, 25, 0x934B5261u, { 19.35f, 21.7f }, { 18.0f, 24.0f }, 32, 22, 0x279083F1u, 15 },
    { 0x5A, 24, 24, 0x7E9F9D4Au, { 11.35f, 16.7f }, { 12.0f, 23.6f }, 32, 24, 0x489E76FAu, 14 },
    { 0x5B, 24, 24, 0xAB785FC6u, { 11.35f, 17.7f }, { 12.0f, 23.6f }, 32, 24, 0x423D4E49u, 14 },
    { 0x5C, 20, 30, 0x63AF83DAu, { 12.35f, 24.7f }, { 13.0f, 29.0f }, 32, 24, 0x50FBAE41u, 9 },
    { 0x56, 32, 32, 0xBDFCD61Cu, { 17.4f, 18.0f }, { 17.4f, 20.2f }, 28, 16, 0x4162FD29u, 11 },          /* the orange fruit of the field, only in his hands */
    { 0x58, 24, 29, 0x6D794E82u, { 13.35f, 19.7f }, { 13.0f, 28.4f }, 44, 24, 0x3C4C4261u, 13 },          /* bamboo shoot */
    { 0x59, 24, 24, 0xC70E7C6Du, { 10.35f, 14.7f }, { 11.0f, 22.5f }, 32, 24, 0xF2C90CA1u, 14 },          /* wild grapes */
    { 0x5D, 32, 27, 0x2BFAB9AFu, { 16.35f, 23.7f }, { 14.0f, 25.4f }, 32, 19, 0xDF94BB3Au, 14 },          /* blue, red, green grass */
    { 0x5E, 32, 27, 0xF621D8FDu, { 16.35f, 23.7f }, { 14.0f, 25.4f }, 32, 19, 0xC69EAC99u, 14 },
    { 0x5F, 32, 27, 0x03B77CADu, { 16.35f, 23.7f }, { 14.0f, 25.4f }, 32, 19, 0x6973A40Du, 14 },
    { 0x22, 32, 27, 0xB983B963u, { 16.0f, 26.0f }, { 16.0f, 26.0f }, 32, 27, 0x4ABCB662u, 11 },          /* turnip */
    { 0x23, 24, 20, 0x2F51C778u, { 12.0f, 19.0f }, { 12.0f, 19.0f }, 32, 19, 0xBAE6AF57u, 11 },          /* potato */
    { 0x24, 20, 28, 0xB1ED3EE1u, { 10.5f, 27.0f }, { 10.5f, 27.0f }, 24, 16, 0x583963AFu, 11 },          /* cucumber */
    { 0x25, 32, 22, 0xB38E644Eu, { 15.7f, 21.0f }, { 15.7f, 21.0f }, 32, 21, 0x4C1C1EB4u, 11 },          /* strawberries */
    { 0x26, 32, 21, 0x4294F9AEu, { 16.0f, 20.5f }, { 16.0f, 20.5f }, 32, 23, 0xF4FCD3CDu, 11 },          /* cabbage */
    { 0x27, 24, 24, 0x34BADECCu, { 12.0f, 21.0f }, { 12.0f, 21.0f }, 32, 24, 0x5A868A21u, 11 },          /* tomato */
    { 0x28, 24, 24, 0xC024BD21u, { 12.4f, 24.4f }, { 12.4f, 24.4f }, 32, 28, 0xB4CD6C84u, 11 },          /* corn */
    { 0x29, 16, 16, 0xB033D9B9u, { 8.0f, 15.4f }, { 8.0f, 15.4f }, 16, 16, 0x023D23A9u, 11 },          /* onion */
    { 0x2A, 24, 21, 0x17911B91u, { 12.0f, 20.0f }, { 12.0f, 20.0f }, 24, 25, 0x493F6754u, 11 },          /* pumpkin */
    { 0x2B, 28, 30, 0xF56999BCu, { 14.0f, 29.0f }, { 14.0f, 29.0f }, 32, 26, 0x11DA1B54u, 11 },          /* pineapple */
    { 0x2C, 24, 26, 0xD1A8C60Bu, { 12.4f, 25.0f }, { 12.4f, 25.0f }, 32, 23, 0x2EE589C6u, 11 },          /* eggplant */
    { 0x2D, 24, 31, 0xD64E8600u, { 10.5f, 30.0f }, { 10.5f, 30.0f }, 32, 24, 0x6CCE794Bu, 11 },          /* carrot */
    { 0x2E, 24, 22, 0x2873A934u, { 12.5f, 21.6f }, { 12.5f, 21.6f }, 32, 13, 0xCE17A2BCu, 11 },          /* sweet potato */
    { 0x2F, 28, 26, 0xED179CE8u, { 15.0f, 26.0f }, { 15.0f, 26.0f }, 32, 20, 0x841F2BA1u, 11 },          /* spinach */
    { 0x30, 24, 23, 0x3E33CF8Cu, { 13.0f, 22.0f }, { 13.0f, 22.0f }, 36, 20, 0x02C11188u, 11 },          /* green pepper */
    { 0x156, 0, 0, 1, { 0, 0 }, { 0, 0 }, 0, 0, 1, 11 },       /* the orange flower as it comes out of a box: 0x56 again, but with its stalk */
#define ORE(code) { code, 0, 0, 1, { 0, 0 }, { 0, 0 }, 0, 0, 1, 10 }
    ORE(0x60), ORE(0x61), ORE(0x62), ORE(0x63), ORE(0x66), ORE(0x67), ORE(0x7A), ORE(0x7B), ORE(0x7C), ORE(0x138) };       /* mystrile, orichalcum, adamantite, the recipe, coins, the power berry, gold, silver, copper, junk */
/* a flower that he cuts on the field is shown by another picture in his hands */
static const struct { int k; u32 sum; float foot[2]; } cut[] = { { 0, 0x0C22EE87u, { 18.5f, 25.0f } }, { 2, 0xA91F06DFu, { 17.6f, 25.3f } }, { 3, 0xBEB2A5F0u, { 17.6f, 25.3f } }, { 4, 0x4006A7E5u, { 17.5f, 26.0f } } };
#define CUTS 4
static model_t model[KINDS * 2]; static float middle[KINDS * 2][24][4]; static thing_t thing[MOST + HANDS * 2]; static struct { int from, n; } batch[KINDS * 2]; static int nseen;
static struct { int k; float x, y, z; } lies[MOST]; static int nlies, place = -1;
static struct { int k; float x, y, away; } hand[HANDS], burst; static int nhand;       /* burst: he threw one and the game shows it broken; away 0: no */
static struct { int k; float x, y, z, size, t; } broken[HANDS]; static int nbroken;
static GLuint prog, dprog, sprog, vao, vbo, ibo, ebo;

static int kind_of(int code) { int k; for (k = 0; k < WILD && kind[k].code != code; k++) {} return k < WILD ? k : -1; }
static int wanted(int k) { return k < WILD || k >= MINED ? port_wild : port_crops; }
static int init(void) {
    static int done; char path[600], *base, *vs, *fs; FILE *f; u8 *b; long n; u32 i, k = 0, nv, ni; const u8 *p;
    if (done) return done > 0;
    done = -1; base = SDL_GetBasePath(); snprintf(path, sizeof path, "%sassets/pick_ups.hmc", base ? base : ""); SDL_free(base);
    if (!(f = fopen(path, "rb"))) { rt_log("wild: no %s\n", path); return 0; }
    fseek(f, 0, SEEK_END); n = ftell(f); rewind(f); b = malloc((size_t)n + 1);
    if (b && n >= 8 + (long)sizeof model + 8 && fread(b, 1, (size_t)n, f) == (size_t)n && !memcmp(b, "HMC1", 4)) memcpy(&k, b + 4, 4);
    fclose(f); if (k != KINDS * 2) { free(b); return 0; }
    memcpy(model, b + 8, sizeof model); p = b + 8 + sizeof model; memcpy(&nv, p, 4); memcpy(&ni, p + 4, 4); p += 8;
    for (i = 0; i < KINDS * 2 && model[i].code == kind[i % KINDS].code; i++) {}         /* the whole ones, then the same in pieces */
    if (i < KINDS * 2 || (long)(p - b) + (long)nv * 20 + (long)ni * 4 > n) { free(b); return 0; }
    for (k = KINDS; k < KINDS * 2; k++) {        /* where the middle of each piece is */
        const u8 *e = p + nv * 20 + model[k].first * 4; float sum[24][4] = { 0 }, lo[24][3], hi[24][3]; int j, a, code = kind[k - KINDS].code; for (j = 0; j < 24; j++) for (a = 0; a < 3; a++) { lo[j][a] = 1e9f; hi[j][a] = -1e9f; }
        for (i = 0; i < model[k].count; i++) { u32 at; s16 x[3]; memcpy(&at, e + i * 4, 4); memcpy(x, p + at * 20, 6); j = p[at * 20 + 18]; if (j > 23) j = 23; for (a = 0; a < 3; a++) { float y = x[a] / 200.0f; sum[j][a] += y; lo[j][a] = fminf(lo[j][a], y); hi[j][a] = fmaxf(hi[j][a], y); } sum[j][3]++; }
        for (j = 0; j < 24; j++) if (sum[j][3] > 0) { for (a = 0; a < 3; a++) middle[k][j][a] = sum[j][a] / sum[j][3]; middle[k][j][3] = code >= 0x5A && code <= 0x5C ? 3.2f : code >= 0x51 && code <= 0x55 ? 1.2f : 0.45f * fminf(hi[j][0] - lo[j][0], fminf(hi[j][1] - lo[j][1], hi[j][2] - lo[j][2])); }
    }
    /* one more thing goes from the corners to the dots: is it in his hands? */
    vs = malloc(strlen(VS) + 128); { const char *m = strstr(VS, "void main()"); sprintf(vs, "%.*sflat out float f_held;\n%.*s f_held = own.w < 0.01 && own.z > 0.0 ? 1.0 : 0.0;\n%s", (int)(m - VS), VS, (int)strlen("void main() {"), m, m + strlen("void main() {")); }
    fs = malloc(strlen(FS) + 128); { const char *m = strstr(FS, "void main()"); sprintf(fs, "%.*sflat in float f_held;\n%s", (int)(m - FS), FS, m); }
    prog = glr_program(vs, fs, "wild flowers"); dprog = glr_program(DVS, DFS, "wild flowers and sun"); sprog = glr_program(SVS, SFS, "under wild flowers"); free(vs); free(fs);
    if (!prog || !dprog || !sprog) { free(b); return 0; }
    gl.GenVertexArrays(1, &vao); gl.GenBuffers(1, &vbo); gl.GenBuffers(1, &ibo); gl.GenBuffers(1, &ebo); gl.BindVertexArray(vao);
    gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo); gl.BufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)ni * 4, p + nv * 20, GL_STATIC_DRAW);
    gl.BindBuffer(GL_ARRAY_BUFFER, vbo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)nv * 20, p, GL_STATIC_DRAW);
    gl.VertexAttribPointer(0, 3, GL_SHORT, 0, 20, (void *)0); gl.VertexAttribPointer(1, 1, GL_UNSIGNED_SHORT, 1, 20, (void *)6); gl.VertexAttribPointer(2, 4, GL_BYTE, 0, 20, (void *)8);
    gl.VertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, 1, 20, (void *)12); gl.VertexAttribPointer(4, 4, GL_UNSIGNED_BYTE, 1, 20, (void *)16);
    gl.BindBuffer(GL_ARRAY_BUFFER, ibo);
    for (i = 0; i < 2; i++) { gl.VertexAttribPointer(5 + i, 4, GL_FLOAT, 0, sizeof *thing, (void *)(size_t)(i * 16)); gl.VertexAttribDivisor(5 + i, 1); }
    for (i = 0; i < 7; i++) gl.EnableVertexAttribArray(i);
    rt_log("wild: %d things, %u triangles\n", KINDS, ni / 3); free(b); done = 1; return 1;
}
static int ready(void) { return gpu_gl && (port_wild || port_crops) && in_play() && init(); }
int  wild_known(int code) { return port_wild && kind_of(code) >= 0 && ready(); }
void wild_begin(void) { nhand = 0; burst.away = 0; }
void wild_list(int code, float x, float y, float z) { if (!code) { nlies = 0; place = RD16(AREA_PLACE); return; } if (nlies < MOST) { lies[nlies].k = kind_of(code); lies[nlies].x = x; lies[nlies].y = y; lies[nlies++].z = z; } }
int  wild_at(float x, float z, float r) { int i; if (port_wild && outdoors() && place == RD16(AREA_PLACE) && ready()) for (i = 0; i < nlies; i++) if (hypotf(lies[i].x - 60 - x, lies[i].z + 60 - z) < r) return 1; return 0; }
static int add_broken(int k, float x, float y, float z, float size) {
    if (nbroken == HANDS) memmove(broken, broken + 1, sizeof *broken * (size_t)--nbroken);
    broken[nbroken].k = k; broken[nbroken].x = x; broken[nbroken].y = y; broken[nbroken].z = z; broken[nbroken].size = size; broken[nbroken++].t = 0; return 1;
}
int  wild_break(int code, float x, float y, float z) { return wild_known(code) ? add_broken(kind_of(code), x, y, z, 0) : 0; }
void wild_clock(int clear) { int i, n = 0; if (clear) { nbroken = 0; return; } for (i = 0; i < nbroken; i++) if ((broken[i].t += 1 / 30.0f) < GONE) broken[n++] = broken[i]; nbroken = n; }

static int known_picture(const glr_vtx_t *v, const glr_prim_t *p) {
    extern u16 texel_at(int tpage, int clut, int u, int v, u32 *at);
    float x0, y0, u0, v0; int i, j, k, page, clut, w, h; u32 sum = 2166136261u; const float *foot;
    if ((!port_wild && !port_crops) || !p->textured || p->semi || p->depth || v[0].z > 0) return 0;
#define LOW(q) fminf(fminf(v[0].q, v[1].q), v[2].q)
#define HIGH(q) fmaxf(fmaxf(v[0].q, v[1].q), v[2].q)
    u0 = LOW(u); v0 = LOW(v); w = (int)(HIGH(u) - u0); h = (int)(HIGH(v) - v0);
    for (k = 0; k < KINDS && !((kind[k].w == w && kind[k].h == h) || (kind[k].bw == w && kind[k].bh == h)); k++) {}
    { static int log_ = -1; if (log_ < 0) log_ = getenv("HMBTN_HOLDLOG") != 0; if (log_ && w > 8 && h > 8 && w < 50 && h < 40 && LOW(u) >= 0) { static u32 had[4000]; static int n; int q; page = p->tpx / 64 | p->tpy / 256 << 4; clut = p->clutx / 16 | p->cluty << 6; for (j = 0; j < h; j++) for (i = 0; i < w; i++) sum = (sum ^ texel_at(page, clut, (int)u0 + i, (int)v0 + j, 0)) * 16777619u; for (q = 0; q < n && had[q] != sum; q++) {} if (q == n && n < 4000) { had[n++] = sum; if (getenv("HMBTN_HOLDPICS")) { char nm[80]; FILE *f; snprintf(nm, sizeof nm, "pic_%08x_%d_%d.raw", sum, w, h); f = fopen(nm, "wb"); if (f) { for (j = 0; j < h; j++) for (i = 0; i < w; i++) { u16 c = texel_at(page, clut, (int)u0 + i, (int)v0 + j, 0); fwrite(&c, 2, 1, f); } fclose(f); } } rt_log("tests: picture %d x %d %08x page %x clut %x at %d %d, holds %x\n", w, h, sum, page, clut, (int)u0, (int)v0, RD16(0x80071A8A)); } sum = 2166136261u; } }        /* tests */
    if (k == KINDS || !ready()) return 0;
    page = p->tpx / 64 | p->tpy / 256 << 4; clut = p->clutx / 16 | p->cluty << 6;
    for (j = 0; j < h; j++) for (i = 0; i < w; i++) sum = (sum ^ texel_at(page, clut, (int)u0 + i, (int)v0 + j, 0)) * 16777619u;
    for (k = 0; k < KINDS && kind[k].sum != sum && kind[k].bsum != sum; k++) {}
    foot = k < KINDS ? kind[k].foot : 0; for (i = 0; k == KINDS && i < CUTS; i++) if (cut[i].sum == sum) { k = cut[i].k; foot = cut[i].foot; }
    if (k == KINDS || !wanted(k)) return 0;
    if (kind[k].bsum == sum) { burst.k = k; burst.x = LOW(x) + w * 0.5f; burst.y = LOW(y) + h - 2; burst.away = glr_list_index * 16.0f + 8.0f; return 1; }
    x0 = LOW(x) + foot[0]; y0 = LOW(y) + foot[1];
    for (i = 0; i < nhand; i++) if (hand[i].x == x0 && hand[i].y == y0) return 1;         /* the other half of the same picture */
    if (nhand == HANDS) return 0;
    hand[nhand].k = k; hand[nhand].x = x0; hand[nhand].y = y0; hand[nhand++].away = glr_list_index * 16.0f + 8.0f;
    return 1;
}
int wild_held(const glr_vtx_t *v, const glr_prim_t *p) {        /* the pictures of the field, or any other of the same thing */
    float f[2]; int i, k, broke, id;
    if (known_picture(v, p)) return 1;
    if ((!port_wild && !port_crops) || !(id = hand_code(v, p, &broke, f)) || id < 0x41 || id == 0x50 || id == 0x57 || !ready()) return 0;
    if (id < 0x50) id -= 0x1F;          /* the vegetables stand here by their seeds */
    if (id == 0x56) id = 0x156;
    for (k = 0; k < KINDS && kind[k].code != id; k++) {}
    if (k == KINDS || !wanted(k)) return 0;
    if (broke) { burst.k = k; burst.x = f[0]; burst.y = f[1] - 1; burst.away = glr_list_index * 16.0f + 8.0f; return 1; }
    for (i = 0; i < nhand; i++) if (hand[i].x == f[0] && hand[i].y == f[1]) return 1;
    if (nhand == HANDS) return 0;
    hand[nhand].k = k; hand[nhand].x = f[0]; hand[nhand].y = f[1]; hand[nhand++].away = glr_list_index * 16.0f + 8.0f;
    return 1;
}

static float part(int a, int b) { u32 h = (u32)a * 0x9E3779B1u ^ ((u32)b + 0x3C6EF372u) * 0x85EBCA6Bu; h ^= h >> 15; h *= 0xC2B2AE35u; h ^= h >> 13; return (h & 0xFFFF) / 65535.0f; }
static void there(const view_t *v, float x, float y, float away, float *w, float *q) {      /* what is seen at this dot, so far away */
    float s[3]; int j; *q = fmaxf(away, 200) / v->h; s[0] = (x + glr_margin - v->ox) * *q - v->t[0]; s[1] = (y - v->oy) * *q - v->t[1]; s[2] = v->h * *q - v->t[2];
    for (j = 0; j < 3; j++) w[j] = v->back[j] * s[0] + v->back[3 + j] * s[1] + v->back[6 + j] * s[2];
}
int wild_step(const view_t *v) {
    static thing_t all[MOST + HANDS * 2]; static int which[MOST + HANDS * 2]; float eye[3], yaw = atan2f(v->m[2], v->m[0]), w[3], q; int i, j, n = 0;
    nseen = 0; if (!ready()) return 0;
    for (i = 0; i < 3; i++) eye[i] = -(v->back[i] * v->t[0] + v->back[3 + i] * v->t[1] + v->back[6 + i] * v->t[2]);
    if (port_wild && outdoors() && place == RD16(AREA_PLACE)) for (i = 0; i < nlies; i++) {
        int k = lies[i].k; item_t it = { kind[k].code, lies[i].x, lies[i].y, lies[i].z }; float a = part((int)it.x, (int)it.z), b = part((int)it.z, (int)it.x);
        if (!item_lie(v, &it, kind[k].pin, kind[k].foot, eye, w, &q)) continue;
        which[n] = k; all[n++] = (thing_t){ w[0], w[1], w[2], q * (0.95f + 0.10f * a), yaw + 0.24f * (b - 0.5f), b, q * kind[k].round, 1 };
    }
    for (i = 0; i < nhand; i++) { there(v, hand[i].x, hand[i].y, hand[i].away, w, &q); which[n] = hand[i].k; all[n++] = (thing_t){ w[0], w[1], w[2], q, yaw, 0.4f, hand[i].away - 6, 0 }; }      /* there where the picture was */
    if (burst.away > 0 && !(nbroken && broken[nbroken - 1].k == burst.k && broken[nbroken - 1].t < 0.4f)) { there(v, burst.x, burst.y, burst.away, w, &q); add_broken(burst.k, w[0], land_height(w[0], w[2], w[1]), w[2], q); }        /* it is shown for a moment only: ours begin there and go on by themselves */
    { static int on = -1; static u32 last; if (on < 0) on = getenv("HMBTN_BREAK") ? (int)strtol(getenv("HMBTN_BREAK"), 0, 16) : 0; if (on && vblank_count > 2500 && vblank_count - last > 120) { float x = (float)(s32)RD32(HERO) - 300, z = (float)(s32)RD32(HERO + 8) + 100; int k = 0; while (k < KINDS && kind[k].code != on) k++; last = vblank_count; if (k < KINDS) add_broken(k, x, land_height(x, z, (float)(s32)RD32(HERO + 4)), z, v->h > 0 ? 13.0f : 0); } }        /* tests: this thing falls apart beside him, over and over */
    for (i = 0; i < nbroken; i++) {
        int k = broken[i].k; item_t it = { kind[k].code, broken[i].x, broken[i].y, broken[i].z }; w[0] = broken[i].x; w[1] = broken[i].y; w[2] = broken[i].z; q = broken[i].size;
        if (!(q > 0) && !item_lie(v, &it, kind[k].pin, kind[k].foot, eye, w, &q)) continue;
        which[n] = k + KINDS; all[n++] = (thing_t){ w[0], w[1], w[2], q, yaw, part((int)w[0], (int)w[2]), -broken[i].t - 0.001f, 0 };
    }
    memset(batch, 0, sizeof batch); for (i = 0; i < n; i++) batch[which[i]].n++;
    for (i = j = 0; i < KINDS * 2; i++) { batch[i].from = j; j += batch[i].n; batch[i].n = 0; }
    for (i = 0; i < n; i++) thing[batch[which[i]].from + batch[which[i]].n++] = all[i];
    nseen = n; if (n) { gl.BindBuffer(GL_ARRAY_BUFFER, ibo); gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof *thing * n, thing, GL_STREAM_DRAW); }
    return n;
}

static void all_of_them(GLuint p) {
    int i; wind_uniforms(p); gl.Uniform4f(gl.GetUniformLocation(p, "u_man"), (float)(s32)RD32(HERO), 0, (float)(s32)RD32(HERO + 8), 0); gl.BindVertexArray(vao);
    for (i = 0; i < KINDS * 2; i++) if (batch[i].n) { if (i >= KINDS) gl.Uniform4fv(gl.GetUniformLocation(p, "u_mid"), 24, middle[i][0]); gl.DrawElementsInstancedBaseInstance(GL_TRIANGLES, (GLsizei)model[i].count, GL_UNSIGNED_INT, (void *)((size_t)model[i].first * 4), batch[i].n, (GLuint)batch[i].from); }
}
void wild_sunpass(const float *m) { if (nseen) { gl.UseProgram(dprog); gl.Uniform4fv(gl.GetUniformLocation(dprog, "u_sunm"), 3, m); all_of_them(dprog); } }
void wild_draw(const view_t *v, int sunny, int trees, int rain) {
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
}
