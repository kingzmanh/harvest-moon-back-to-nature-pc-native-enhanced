/* The picture on the graphics card (OpenGL 4.5). gpu.c hands every primitive
 * over in order; they are drawn into a copy of the console's VRAM that is
 * gpu_scale times larger, with the console's own rules (texture windows,
 * palettes, transparent texel 0, the four ways of mixing). Drawing order
 * decides what is seen, as on the console; the depth of what was drawn is
 * kept as well, so that new things (grass.c) can stand between the old ones. */
#include <windows.h>
#include <SDL.h>
#include <stddef.h>
#include <math.h>
#include "glr.h"
#include "smooth.h"
#include "dish.h"
#include "water.h"
#include "weeds.h"
#include "stones.h"
#include "apples.h"
#include "wild.h"
#include "catch.h"
#include "cat.h"
#include "flats.h"
#include "rooms.h"
#include "lights.h"
#include "fireflies.h"
#include "fireworks.h"
#include "shooting.h"

glfn_t gl;
int gpu_gl;
static SDL_Window *gwin;
static SDL_GLContext ctx;
static GLuint fbo, col_tex, vtex, tmp_tex, vao, vbo, prog, frame_tex, frame_fbo;
static GLint u_pass, u_view;
/* The two pictures the console shows in turn, VRAM 0..319 x 0..479, have a
 * large copy of their own, with room for more of the scene on both sides. */
static GLuint wide_fbo, wide_tex, dep_tex;
static GLuint front_fbo, front_tex; static int front_new;      /* how near the nearest piece of the area is, everywhere in the picture */
#define SHOWN_W 320
#define SHOWN_H 480
int port_widescreen = 1;    /* hmbtn.ini: 0 = 4:3, 1 = as wide as the window */
int glr_margin;             /* the room on each side, in the console's pixels */
int glr_want_scale;         /* the sharpness asked for; taken over between two pictures */
int glr_scene_seen;         /* the game has made a 3D scene for the next picture */
static int wide_now;        /* the picture being drawn has one: it fills the sides */
/* packets of the next picture (addresses) that belong to the sides: 1 a background that goes on there, 2 signs that sit at the right edge */
static struct { u32 from, to; int kind; } mark_next[8], mark[8];
static int nmark_next, nmark;
void glr_mark(u32 from, u32 to, int kind) { if (nmark_next < 8 && to > from) { mark_next[nmark_next].from = from; mark_next[nmark_next].to = to; mark_next[nmark_next++].kind = kind; } }
static int frame_w, frame_h;

typedef struct { float x, y, z, w, u, v; u8 c[4]; u8 lim[4]; u32 tex, clut, win; } gv_t;
enum { TX_TEXTURED = 1 << 7, TX_RAW = 1 << 8, TX_SEMI = 1 << 9, TX_FILT = 1 << 12, TX_MSET = 1 << 13, TX_COPY = 1 << 14, TX_AREA = 1 << 15, TX_PERSON = 1 << 17 };
typedef struct { int first, count, x1, y1, x2, y2; int sub, zwrite, shown, sides; } batch_t;
static gv_t *q; static int qn, qcap;
static batch_t *bq; static int bn, bcap;

typedef struct { int x1, y1, x2, y2; } area_t;      /* empty when x2 <= x1 */
static area_t up_dirty, draw_dirty;
static void grow(area_t *a, int x1, int y1, int x2, int y2) {
    if (x2 <= x1 || y2 <= y1) return;
    if (a->x2 <= a->x1) { a->x1 = x1; a->y1 = y1; a->x2 = x2; a->y2 = y2; return; }
    if (x1 < a->x1) a->x1 = x1;
    if (y1 < a->y1) a->y1 = y1;
    if (x2 > a->x2) a->x2 = x2;
    if (y2 > a->y2) a->y2 = y2;
}
static int hits(const area_t *a, int x1, int y1, int x2, int y2) { return a->x1 < x2 && x1 < a->x2 && a->y1 < y2 && y1 < a->y2; }

static const char *VS =
"#version 450 core\n"
"layout(location=0) in vec4 pos; layout(location=1) in vec2 uv; layout(location=2) in vec4 col;\n"
"layout(location=3) in uvec4 lim; layout(location=4) in uvec3 tex;\n"
"out vec2 f_uv; out vec4 f_col; out vec2 f_pos; flat out uvec4 f_lim; flat out uvec3 f_tex; uniform vec3 u_view;\n"
"void main() {\n"
"  gl_Position = vec4(((pos.x + u_view.x) * u_view.y - 1.0) * pos.w, (pos.y * u_view.z - 1.0) * pos.w, pos.z, pos.w);\n"
"  f_uv = uv; f_col = col; f_pos = pos.xy; f_lim = lim; f_tex = tex;\n"
"}\n";
static const char *FS =
"#version 450 core\n"
"in vec2 f_uv; in vec4 f_col; in vec2 f_pos; flat in uvec4 f_lim; flat in uvec3 f_tex;\n"
"layout(location=0, index=0) out vec4 o_col; layout(location=0, index=1) out vec4 o_keep;\n"
"layout(binding=0) uniform usampler2D vram; layout(binding=1) uniform sampler2D front;\n"
"uniform int u_pass;\n"                                  /* 0 all; 1 only what covers; 2 only what mixes; 3 the area's own faces, for their distance */
"uint word(int x, int y) { return texelFetch(vram, ivec2(x & 1023, y & 1023), 0).r; }\n"
"uint texel(int u, int v) {\n"
"  int mx = int(f_tex.z & 31u) * 8, my = int(f_tex.z >> 5 & 31u) * 8, ox = int(f_tex.z >> 10 & 31u) * 8, oy = int(f_tex.z >> 15 & 31u) * 8;\n"
"  u &= 255; v &= 255; u = (u & ~mx) | (ox & mx); v = (v & ~my) | (oy & my);\n"
"  int tx = int(f_tex.x & 15u) * 64, ty = int(f_tex.x >> 4 & 1u) * 256 + int(f_tex.x >> 16 & 1u) * 512, cx = int(f_tex.y & 1023u), cy = int(f_tex.y >> 10);\n"
"  uint dep = f_tex.x >> 5 & 3u;\n"
"  if (dep == 0u) return word(cx + int(word(tx + (u >> 2), ty + v) >> uint((u & 3) * 4) & 15u), cy);\n"
"  if (dep == 1u) return word(cx + int(word(tx + (u >> 1), ty + v) >> uint((u & 1) * 8) & 255u), cy);\n"
"  return word(tx + u, ty + v);\n"
"}\n"
"vec3 rgb(uint t) { uvec3 c = uvec3(t & 31u, t >> 5 & 31u, t >> 10 & 31u) << 3; return vec3(c | (c >> 5)); }\n"
"void main() {\n"
/* The console draws the area's faces one after the other, sorted by their middles. Where that goes wrong a face lies over
 * one that is well in front of it, and as he walks the order changes: pieces of roofs, steps and flower boxes came and went. */
"  if ((f_tex.x & 32768u) != 0u) { float n = u_pass == 3 ? 0.0 : texelFetch(front, ivec2(gl_FragCoord.xy), 0).r; if (n > 0.0 && 4.0 / gl_FragCoord.z - 4.0 / n > 40.0) discard; } else if (u_pass == 3 && ((f_tex.x & 131072u) == 0u || f_pos.y < float(f_tex.z >> 20))) discard;\n"
"  vec3 c = floor(f_col.rgb * 255.0 + 0.01); bool semi = (f_tex.x & 512u) != 0u; float stp = 0.0;\n"
"  if ((f_tex.x & 16384u) != 0u) {\n"
"    uint t = word(int(floor(f_pos.x)), int(floor(f_pos.y)));\n"
"    o_col = vec4(rgb(t) / 255.0, float(t >> 15)); o_keep = vec4(0.0); return;\n"
"  }\n"
"  if ((f_tex.x & 128u) != 0u) {\n"
"    ivec2 lo = ivec2(f_lim.xy), hi = ivec2(f_lim.zw), i = clamp(ivec2(floor(f_uv + 1e-4)), lo, hi);\n"
"    uint t = texel(i.x, i.y); vec3 tc = rgb(t);\n"
"    if ((f_tex.x & 4096u) != 0u) {\n"
"      vec2 f = f_uv - 0.5; ivec2 b = ivec2(floor(f)); vec2 a = f - vec2(b);\n"
"      ivec2 l2 = max(lo - 1, 0), h2 = min(hi + 1, 255), p0 = clamp(b, l2, h2), p1 = clamp(b + 1, l2, h2);\n"
"      uint t0 = texel(p0.x, p0.y), t1 = texel(p1.x, p0.y), t2 = texel(p0.x, p1.y), t3 = texel(p1.x, p1.y);\n"
"      if (t0 != 0u && t1 != 0u && t2 != 0u && t3 != 0u) { t = a.x < 0.5 ? (a.y < 0.5 ? t0 : t2) : (a.y < 0.5 ? t1 : t3); tc = mix(mix(rgb(t0), rgb(t1), a.x), mix(rgb(t2), rgb(t3), a.x), a.y); }\n"
"    }\n"
"    if (t == 0u) discard;\n"
"    stp = float(t >> 15); semi = semi && stp > 0.0;\n"
"    c = (f_tex.x & 256u) != 0u ? tc : tc * c / 128.0;\n"
"  }\n"
"  if ((u_pass == 1 && semi) || (u_pass == 3 && semi) || (u_pass == 2 && !semi)) discard;\n"
"  c = min(floor(c), 255.0) / 255.0;\n"
"  if ((f_tex.x & 8192u) != 0u) stp = 1.0;\n"
"  uint m = f_tex.x >> 10 & 3u; float f = 1.0, k = 0.0;\n"
"  if (semi) { f = m == 0u ? 0.5 : m == 3u ? 0.25 : 1.0; k = m == 0u ? 0.5 : 1.0; }\n"
"  float a = 1.0 - float(f_tex.x >> 18 & 63u) / 63.0; k = 1.0 - (1.0 - k) * a;\n"
"  o_col = vec4(c * f * a, stp); o_keep = vec4(k, k, k, 0.0);\n"
"}\n";

GLuint glr_program(const char *vs, const char *fs, const char *what) {
    GLuint p = gl.CreateProgram(), s[2];
    const char *src[2] = { vs, fs };
    char msg[2048]; GLint ok; int i;
    for (i = 0; i < 2; i++) {
        s[i] = gl.CreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
        gl.ShaderSource(s[i], 1, &src[i], 0); gl.CompileShader(s[i]);
        gl.GetShaderiv(s[i], GL_COMPILE_STATUS, &ok);
        if (!ok) { gl.GetShaderInfoLog(s[i], sizeof msg, 0, msg); rt_log("%s shader %d: %s\n", what, i, msg); return 0; }
        gl.AttachShader(p, s[i]);
    }
    gl.LinkProgram(p); gl.GetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { gl.GetProgramInfoLog(p, sizeof msg, 0, msg); rt_log("%s link: %s\n", what, msg); return 0; }
    return p;
}

static void APIENTRY on_message(GLenum src, GLenum type, GLuint id, GLenum sev, GLsizei n, const GLchar *m, const void *u) {
    static int count;
    (void)src; (void)id; (void)n; (void)u;
    if (sev == GL_DEBUG_SEVERITY_NOTIFICATION || type == GL_DEBUG_TYPE_PERFORMANCE || type == GL_DEBUG_TYPE_OTHER) return;
    if (count++ < 20) rt_log("OpenGL: %s\n", m);
}

static GLuint make_tex(GLenum fmt, int w, int h) {
    GLuint t;
    gl.GenTextures(1, &t); gl.BindTexture(GL_TEXTURE_2D, t); gl.TexStorage2D(GL_TEXTURE_2D, 1, fmt, w, h);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    return t;
}

static int shown_area(int x1, int x2, int y2) { return x2 <= SHOWN_W && y2 <= SHOWN_H && gpu.disp_w <= SHOWN_W && x1 < x2; }

/* the large copies, for the present sharpness and width */
static int make_targets(void) {
    int S = gpu_scale;
    if (col_tex) { gl.DeleteTextures(1, &col_tex); gl.DeleteTextures(1, &wide_tex); gl.DeleteTextures(1, &dep_tex); gl.DeleteTextures(1, &front_tex); }
    if (tmp_tex) { gl.DeleteTextures(1, &tmp_tex); tmp_tex = 0; }
    col_tex = make_tex(GL_RGBA8, 1024 * S, 512 * S);
    wide_tex = make_tex(GL_RGBA8, (SHOWN_W + 2 * glr_margin) * S, SHOWN_H * S);
    dep_tex = make_tex(GL_DEPTH_COMPONENT32F, (SHOWN_W + 2 * glr_margin) * S, SHOWN_H * S);
    front_tex = make_tex(GL_DEPTH_COMPONENT32F, (SHOWN_W + 2 * glr_margin) * S, SHOWN_H * S);
    if (!fbo) { gl.GenFramebuffers(1, &front_fbo); gl.GenFramebuffers(1, &fbo); gl.GenFramebuffers(1, &wide_fbo); }
    gl.Disable(GL_SCISSOR_TEST); gl.DepthMask(1); gl.ClearColor(0, 0, 0, 0); gl.ClearDepth(0);
    gl.BindFramebuffer(GL_FRAMEBUFFER, fbo);
    gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, col_tex, 0);
    if (gl.CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return 0;
    gl.Clear(GL_COLOR_BUFFER_BIT);
    gl.BindFramebuffer(GL_FRAMEBUFFER, wide_fbo);
    gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, wide_tex, 0);
    gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, dep_tex, 0);
    if (gl.CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return 0;
    gl.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    gl.BindFramebuffer(GL_FRAMEBUFFER, front_fbo); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, front_tex, 0); gl.Clear(GL_DEPTH_BUFFER_BIT);
    return 1;
}

/* how much room the window leaves beside a 4:3 picture; HMBTN_ASPECT=16:9 for tests without a window */
static int margin_wanted(void) {
    static float test = -1; int w, h; float a;
    if (test < 0) { float p = 0, q = 1; test = getenv("HMBTN_ASPECT") && sscanf(getenv("HMBTN_ASPECT"), "%f:%f", &p, &q) >= 1 ? p / q : 0; }
    if (!port_widescreen) return 0;
    SDL_GL_GetDrawableSize(gwin, &w, &h);
    a = test > 0 ? test : h > 0 ? (float)w / h : 0;
    if (a > 2.4f) a = 2.4f;                         /* up to 21:9 */
    return a <= 4 / 3.0f ? 0 : (int)(120 * a - 160 + 0.5f);
}

/* before the window is made: what kind of window it has to be */
void glr_attributes(void) {
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4); SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 5);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1); SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
}

int glr_init(void *window) {
    const char *missing = 0;
    GLint maxsz = 0;
    gwin = (SDL_Window *)window;
    ctx = SDL_GL_CreateContext(gwin);
    if (!ctx) { rt_log("OpenGL 4.5: %s\n", SDL_GetError()); return 0; }
#define X(ret, name, args) if (!(*(void **)&gl.name = SDL_GL_GetProcAddress("gl" #name))) missing = #name;
    GL_FUNCS(X)
#undef X
    if (missing) { rt_log("OpenGL: gl%s is missing\n", missing); SDL_GL_DeleteContext(ctx); return 0; }
    rt_log("graphics card: %s, OpenGL %s\n", gl.GetString(GL_RENDERER), gl.GetString(GL_VERSION));
    SDL_GL_SetSwapInterval(0);
    gl.DebugMessageCallback(on_message, 0); gl.Enable(GL_DEBUG_OUTPUT);
    gl.GetIntegerv(GL_MAX_TEXTURE_SIZE, &maxsz);
    while (gpu_scale > 1 && 1024 * gpu_scale > maxsz) gpu_scale--;
    prog = glr_program(VS, FS, "picture");
    if (!prog) { SDL_GL_DeleteContext(ctx); return 0; }
    u_pass = gl.GetUniformLocation(prog, "u_pass"); u_view = gl.GetUniformLocation(prog, "u_view");
    vtex = make_tex(GL_R16UI, 1024, 1024);
    gl.ClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE);      /* depth: GLR_NEAR / distance, the nearest is 1 */
    glr_margin = margin_wanted(); glr_want_scale = gpu_scale;
    if (!make_targets()) { rt_log("OpenGL: no frame buffer\n"); SDL_GL_DeleteContext(ctx); return 0; }
    gl.GenVertexArrays(1, &vao); gl.BindVertexArray(vao);
    gl.GenBuffers(1, &vbo); gl.BindBuffer(GL_ARRAY_BUFFER, vbo);
    gl.VertexAttribPointer(0, 4, GL_FLOAT, 0, sizeof(gv_t), (void *)offsetof(gv_t, x));
    gl.VertexAttribPointer(1, 2, GL_FLOAT, 0, sizeof(gv_t), (void *)offsetof(gv_t, u));
    gl.VertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, 1, sizeof(gv_t), (void *)offsetof(gv_t, c));
    gl.VertexAttribIPointer(3, 4, GL_UNSIGNED_BYTE, sizeof(gv_t), (void *)offsetof(gv_t, lim));
    gl.VertexAttribIPointer(4, 3, GL_UNSIGNED_INT, sizeof(gv_t), (void *)offsetof(gv_t, tex));
    { int i; for (i = 0; i < 5; i++) gl.EnableVertexAttribArray(i); }
    grow(&up_dirty, 0, 0, 1024, 512);
    gpu_gl = 1;
    return 1;
}

/* the console's texture memory on the card, brought up to date */
static void sync_vram(area_t *a) {
    if (a->x2 <= a->x1) return;
    gl.BindTexture(GL_TEXTURE_2D, vtex);
    gl.PixelStorei(GL_UNPACK_ROW_LENGTH, 1024); gl.PixelStorei(GL_UNPACK_ALIGNMENT, 2);
    gl.TexSubImage2D(GL_TEXTURE_2D, 0, a->x1, a->y1, a->x2 - a->x1, a->y2 - a->y1, GL_RED_INTEGER, GL_UNSIGNED_SHORT, &vram[a->y1 * 1024 + a->x1]);
    gl.PixelStorei(GL_UNPACK_ROW_LENGTH, 0); gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
    a->x1 = a->x2 = 0;
}

static void target(int shown) {     /* drawing into the large VRAM, or into the pictures that are shown */
    int W = shown ? SHOWN_W + 2 * glr_margin : 1024, H = shown ? SHOWN_H : 512;
    gl.BindFramebuffer(GL_FRAMEBUFFER, shown ? wide_fbo : fbo);
    gl.Viewport(0, 0, W * gpu_scale, H * gpu_scale);
    gl.UseProgram(prog); gl.Uniform3f(u_view, shown ? (float)glr_margin : 0, 2.0f / W, 2.0f / H);
}
GLuint glr_shown_fbo(void) { return wide_fbo; }
GLuint glr_shown_tex(void) { return wide_tex; }

/* the area's faces of this batch of drawing once by themselves: only how near they are */
static void front_draw(void) {
    static int off = -1; int i, S = gpu_scale;
    if (off < 0) off = getenv("HMBTN_ORDER") != 0;         /* tests: the console's order alone */
    for (i = 0; i < bn && !(bq[i].shown && bq[i].zwrite); i++) ;
    if (i == bn) return;
    target(1); gl.BindFramebuffer(GL_FRAMEBUFFER, front_fbo); gl.DepthMask(1);
    if (front_new) { gl.Disable(GL_SCISSOR_TEST); gl.ClearDepth(0); gl.Clear(GL_DEPTH_BUFFER_BIT); front_new = 0; }
    if (off) return;
    gl.Enable(GL_SCISSOR_TEST); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GREATER); gl.Disable(GL_CULL_FACE); gl.Disable(GL_BLEND); gl.Uniform1i(u_pass, 3);
    for (; i < bn; i++) {
        batch_t *b = &bq[i];
        if (!b->shown || !b->zwrite || b->x2 <= b->x1 || b->y2 <= b->y1 || !b->count) continue;
        if (b->sides) gl.Scissor(0, b->y1 * S, (SHOWN_W + 2 * glr_margin) * S, (b->y2 - b->y1) * S);
        else gl.Scissor((b->x1 + glr_margin) * S, b->y1 * S, (b->x2 - b->x1) * S, (b->y2 - b->y1) * S);
        gl.DrawArrays(GL_TRIANGLES, b->first, b->count);
    }
}
void glr_flush(void) {
    int i, S = gpu_scale, now = -1;
    if (!qn) return;
    sync_vram(&up_dirty);
    gl.ActiveTexture(GL_TEXTURE0); gl.BindTexture(GL_TEXTURE_2D, vtex);
    gl.BindVertexArray(vao); gl.BindBuffer(GL_ARRAY_BUFFER, vbo);
    gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)qn * sizeof(gv_t), q, GL_STREAM_DRAW);
    front_draw();
    gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D, front_tex); gl.ActiveTexture(GL_TEXTURE0);
    gl.Enable(GL_SCISSOR_TEST); gl.Enable(GL_BLEND); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_ALWAYS); gl.Disable(GL_CULL_FACE);
    gl.BlendFuncSeparate(GL_ONE, GL_SRC1_COLOR, GL_ONE, GL_ZERO);
    for (i = 0; i < bn; i++) {
        batch_t *b = &bq[i];
        if (b->x2 <= b->x1 || b->y2 <= b->y1 || !b->count) continue;
        if (b->shown != now) target(now = b->shown);
        if (b->sides) gl.Scissor(0, b->y1 * S, (SHOWN_W + 2 * glr_margin) * S, (b->y2 - b->y1) * S);
        else gl.Scissor((b->x1 + (now ? glr_margin : 0)) * S, b->y1 * S, (b->x2 - b->x1) * S, (b->y2 - b->y1) * S);
        gl.DepthMask(b->zwrite != 0);
        if (b->sub) {       /* what is there minus the new: covering texels first, then the mixing ones */
            gl.Uniform1i(u_pass, 1); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.DrawArrays(GL_TRIANGLES, b->first, b->count);
            gl.Uniform1i(u_pass, 2); gl.BlendEquationSeparate(GL_FUNC_REVERSE_SUBTRACT, GL_FUNC_ADD);
        } else { gl.Uniform1i(u_pass, 0); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); }
        gl.DrawArrays(GL_TRIANGLES, b->first, b->count);
    }
    gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
    gl.DepthMask(1);
    qn = bn = 0;
}

static gv_t *add(int n, int x1, int y1, int x2, int y2, int sub, int zwrite, int shown, int sides) {
    batch_t *b = bn ? &bq[bn - 1] : 0;
    gv_t *r;
    if (qn + n > qcap) { qcap = qcap ? qcap * 2 : 16384; q = (gv_t *)realloc(q, sizeof(gv_t) * qcap); }
    if (!b || b->x1 != x1 || b->y1 != y1 || b->x2 != x2 || b->y2 != y2 || b->sub != sub || b->zwrite != zwrite || b->shown != shown || b->sides != sides) {
        if (bn == bcap) { bcap = bcap ? bcap * 2 : 256; bq = (batch_t *)realloc(bq, sizeof(batch_t) * bcap); }
        b = &bq[bn++];
        b->first = qn; b->count = 0; b->x1 = x1; b->y1 = y1; b->x2 = x2; b->y2 = y2; b->sub = sub; b->zwrite = zwrite; b->shown = shown; b->sides = sides;
    }
    r = q + qn; qn += n; b->count += n;
    return r;
}

float glr_shadow[GLR_SHADOWS][4], glr_shadow_away[GLR_SHADOWS], glr_shadow_size[GLR_SHADOWS]; int glr_nshadow; float glr_held[GLR_HELD][5]; int glr_nheld; u32 glr_held_last;        /* when there was one */
GLuint glr_depth(void) { return dep_tex; }
GLuint glr_vram(void) { sync_vram(&up_dirty); return vtex; }
int glr_list_index = -1;    /* the main list's entry being drawn, -1 in the other lists */
/* A person is one flat picture, and the console sorts it by his feet. What he holds down in front of him (a hammer on the
 * ground) hangs below them, and the square of ground there, nearer by its middle, was painted over it: a notch. The packets
 * from..to are such a picture; below the line of his feet it now lies on the ground that is seen there (1 / distance =
 * a + b * line), and no ground behind that is painted over it. */
typedef struct { u32 from, to; float a, b, feet; } fwd_t;
static fwd_t fwd[8], fwd_next[8]; static int nfwd, nfwd_next;
void glr_forward(u32 from, u32 to, float a, float b, float feet) { static int off = -1; if (off < 0) off = getenv("HMBTN_NOFORWARD") != 0; if (!off && nfwd_next < 8 && to > from) fwd_next[nfwd_next++] = (fwd_t){ from & 0xFFFFFF, to & 0xFFFFFF, a, b, feet }; }
/* who walks out of the area fades on the way (coop.c): how much of the packets from..to is gone, 0 nothing, 63 all */
typedef struct { u32 from, to; int gone; } fade_t;
static fade_t fade[4], fade_next[4]; static int nfade, nfade_next;
void glr_fade(u32 from, u32 to, int gone) { if (nfade_next < 4 && to > from) fade_next[nfade_next++] = (fade_t){ from & 0xFFFFFF, to & 0xFFFFFF, gone < 0 ? 0 : gone > 63 ? 63 : gone }; }
int glr_faded(void) { int i; u32 at = gpu_src & 0xFFFFFF; if (glr_list_index >= 1) for (i = 0; i < nfade; i++) if (at >= fade[i].from && at < fade[i].to) return fade[i].gone; return 0; }
static float forward(float z, float y, int *feet) {
    int i; u32 at = gpu_src & 0xFFFFFF;
    for (i = 0; i < nfwd; i++) if (at >= fwd[i].from && at < fwd[i].to) { float g = GLR_NEAR * 1.006f * (fwd[i].a + fwd[i].b * (y - smooth_dy - gpu.ofs_y)); *feet = (int)fwd[i].feet + gpu.ofs_y + (int)lroundf(smooth_dy); return g > z && g < 1.3f * z ? g : z; }
    return z;
}
/* only what is below his feet comes forward: a triangle that goes across that line is cut there, else his head comes along and covers what he carries */
static int cut_at(const glr_vtx_t *v, float line, glr_vtx_t (*out)[3]) {
    int k, n = 0, m = 0, i; glr_vtx_t up[4], low[4];
    for (k = 0; k < 3; k++) {
        const glr_vtx_t *a = &v[k], *b = &v[(k + 1) % 3]; if (a->y <= line) up[n++] = *a; if (a->y >= line) low[m++] = *a;
        if ((a->y < line && b->y > line) || (a->y > line && b->y < line)) { float f = (line - a->y) / (b->y - a->y); glr_vtx_t c = *a; c.x += (b->x - a->x) * f; c.y = line; c.u += (b->u - a->u) * f; c.v += (b->v - a->v) * f; if (n < 4) up[n++] = c; if (m < 4) low[m++] = c; }
    }
    k = 0; for (i = 2; i < n; i++, k++) { out[k][0] = up[0]; out[k][1] = up[i - 1]; out[k][2] = up[i]; }
    for (i = 2; i < m; i++, k++) { out[k][0] = low[0]; out[k][1] = low[i - 1]; out[k][2] = low[i]; }
    return k;
}
static float list_depth(void) {     /* a list entry holds what is 16 units deep */
    return glr_list_index < 1 ? 1.0f : GLR_NEAR / (glr_list_index * 16.0f + 8.0f);
}

/* A door and its frame leave a slit of a hair, and the black behind the door showed through as dashes; the console's whole
 * dots hid it. The outer edges of such a thing (not the line between a face's halves) go out by a hair. */
int glr_inner = -1;         /* the edge that is not an outer one: from this corner to the next */
static void widen(glr_vtx_t *o, const glr_vtx_t *v) {
    double ar = (double)(v[1].x - v[0].x) * (v[2].y - v[0].y) - (double)(v[2].x - v[0].x) * (v[1].y - v[0].y), n[3][3]; int i;
    memcpy(o, v, 3 * sizeof *v); if (fabs(ar) < 1) return;
    for (i = 0; i < 3; i++) {           /* the edge from corner i to the next as a line, pointing inside */
        const glr_vtx_t *a = &v[i], *b = &v[(i + 1) % 3]; double dx = b->x - a->x, dy = b->y - a->y, l = sqrt(dx * dx + dy * dy), s = ar < 0 ? -1 : 1;
        if (l < 0.5) return;
        n[i][0] = -dy / l * s; n[i][1] = dx / l * s; n[i][2] = -(n[i][0] * a->x + n[i][1] * a->y) + (i == glr_inner ? 0 : 0.3);
    }
    for (i = 0; i < 3; i++) {
        const double *p = n[(i + 2) % 3], *r = n[i]; double d = p[0] * r[1] - p[1] * r[0], x, y, l[3], w, far_; int k;
        if (fabs(d) < 0.1) continue;
        x = (p[1] * r[2] - r[1] * p[2]) / d; y = (r[0] * p[2] - p[0] * r[2]) / d; far_ = hypot(x - v[i].x, y - v[i].y); if (far_ > 1) { x = v[i].x + (x - v[i].x) / far_; y = v[i].y + (y - v[i].y) / far_; }
        l[1] = ((x - v[0].x) * (v[2].y - v[0].y) - (v[2].x - v[0].x) * (y - v[0].y)) / ar; l[2] = ((v[1].x - v[0].x) * (y - v[0].y) - (x - v[0].x) * (v[1].y - v[0].y)) / ar; l[0] = 1 - l[1] - l[2];
        for (w = 0, k = 0; k < 3; k++) w += l[k] / v[k].z;
        if (w <= 0) continue;
        o[i].x = (float)x; o[i].y = (float)y; o[i].z = (float)(1 / w);
        o[i].u = (float)((l[0] * v[0].u / v[0].z + l[1] * v[1].u / v[1].z + l[2] * v[2].u / v[2].z) / w); o[i].v = (float)((l[0] * v[0].v / v[0].z + l[1] * v[1].v / v[1].z + l[2] * v[2].v / v[2].z) / w);
    }
}

/* corners in VRAM pixels; z the distance, or 0 when only the list knows it */
void glr_triangle(const glr_vtx_t *v, const glr_prim_t *p, int filt) {
    glr_vtx_t wider[3]; static int hair = -1; if (hair < 0) hair = getenv("HMBTN_HAIR") == 0;      /* tests: as it was */
    if (p->area == 2 && hair && glr_list_index >= 0 && !p->semi && v[0].z > 0 && v[1].z > 0 && v[2].z > 0) { widen(wider, v); v = wider; }
    int k, exact = v[0].z > 0 && v[1].z > 0 && v[2].z > 0, sub = p->semi && p->semi_mode == 2;
    u32 tex = (p->area == 1 && exact ? TX_AREA : 0) | (p->tpx / 64) | (p->tpy / 256 & 1) << 4 | (p->tpy >= 512) << 16 | p->depth << 5 | (p->textured ? TX_TEXTURED : 0) | (p->raw ? TX_RAW : 0)
        | (p->semi ? TX_SEMI : 0) | p->semi_mode << 10 | (filt ? TX_FILT : 0) | (gpu.mask_set ? TX_MSET : 0);
    float z = list_depth(); int gone = nfade ? glr_faded() : 0; tex |= (u32)gone << 18;
    if (glr_list_index >= 0 && water_hides(p)) return;
    if (glr_list_index >= 0 && (weeds_held(v, p) || stones_held(v, p) || apples_held(v, p) || wild_held(v, p) || catch_held(v, p) || cat_held(v, p))) {
        glr_held_last = vblank_count;
        float r[5] = { fminf(fminf(v[0].x, v[1].x), v[2].x), fminf(fminf(v[0].y, v[1].y), v[2].y), fmaxf(fmaxf(v[0].x, v[1].x), v[2].x), fmaxf(fmaxf(v[0].y, v[1].y), v[2].y), glr_list_index * 16.0f + 8.0f };
        if (glr_nheld < GLR_HELD && !(glr_nheld && !memcmp(glr_held[glr_nheld - 1], r, sizeof r))) memcpy(glr_held[glr_nheld++], r, sizeof r);
        if (rooms_ready()) flats_part(v, p);        /* in a room its outline still throws the shadow */
        return;
    }
    if (glr_list_index >= 0) dish_see(v, p);
    int shown = shown_area(gpu.clip_x1, gpu.clip_x2 + 1, gpu.clip_y2 + 1), sides = 0, cover = 0, feet = 0, i; float move = 0;
    gv_t *o;
    if (shown && wide_now && glr_margin && gpu.clip_x1 == 0 && gpu.clip_x2 == SHOWN_W - 1) {
        /* the scene goes on at the sides, and so does what covers the whole picture (tints, fades); windows and signs stay in the middle */
        cover = !p->textured && !exact && fminf(fminf(v[0].x, v[1].x), v[2].x) <= 0 && fmaxf(fmaxf(v[0].x, v[1].x), v[2].x) >= SHOWN_W;
        sides = glr_list_index >= 0 || cover;
        for (i = 0; i < nmark; i++) if (gpu_src >= mark[i].from && gpu_src < mark[i].to) { sides = 1; if (mark[i].kind == 2) move = (float)glr_margin; }
    }
    if (sub && shown && !p->textured && !exact && glr_list_index < 0) { int lit = lights_tint(gpu_src, v[0].r, v[0].g, v[0].b); lit |= fireflies_tint(gpu_src, v[0].r, v[0].g, v[0].b, lit); lit |= nightsky_tint(gpu_src, v[0].r, v[0].g, v[0].b, lit); lit |= shooting_tint(gpu_src, v[0].r, v[0].g, v[0].b, lit); lit |= fireworks_tint(gpu_src, v[0].r, v[0].g, v[0].b, lit); lit |= catch_tint(gpu_src, v[0].r, v[0].g, v[0].b, lit); if (lit) return; }       /* the evening gets dark, but not where a lamp burns */
    if (p->textured && draw_dirty.x2 > draw_dirty.x1) {      /* made of something that was drawn a moment ago? */
        int w = 64 << p->depth, cw = p->depth == 0 ? 16 : 256;
        if (hits(&draw_dirty, p->tpx, p->tpy, p->tpx + w, p->tpy + 256) || (p->depth < 2 && hits(&draw_dirty, p->clutx, p->cluty, p->clutx + cw, p->cluty + 1))) {
            glr_flush();
            sync_vram(&draw_dirty);
        }
    }
    glr_vtx_t piece[4][3]; int npiece = 1, j, below = 1; memcpy(piece[0], v, sizeof piece[0]);
    if (nfwd && !exact && glr_list_index >= 1 && p->textured && !p->semi) {
        forward(z, v[0].y, &feet);
        if (feet > 0) { float top = fminf(fminf(v[0].y, v[1].y), v[2].y), low = fmaxf(fmaxf(v[0].y, v[1].y), v[2].y); if (top < feet && low > feet) npiece = cut_at(v, (float)feet, piece); }
    }
    for (j = 0; j < npiece; j++) {
        const glr_vtx_t *w = piece[j]; if (feet > 0) below = fmaxf(fmaxf(w[0].y, w[1].y), w[2].y) > feet + 0.01f;
        o = add(3, gpu.clip_x1, gpu.clip_y1, gpu.clip_x2 + 1, gpu.clip_y2 + 1, sub, glr_list_index >= 0 && !p->semi && gone < 32, shown, sides);
        for (k = 0; k < 3; k++, o++) {
            o->x = w[k].x + move; o->y = w[k].y;
            if (cover) o->x = o->x <= 0 ? (float)-glr_margin : o->x >= SHOWN_W ? (float)(SHOWN_W + glr_margin) : o->x;
            if (exact) { o->z = GLR_NEAR; o->w = w[k].z; } else { o->z = glr_list_index >= 1 && p->textured && below ? forward(z, w[k].y, &feet) : z; o->w = 1; }
            o->u = w[k].u; o->v = w[k].v;
            o->c[0] = (u8)w[k].r; o->c[1] = (u8)w[k].g; o->c[2] = (u8)w[k].b; o->c[3] = 255;
            o->lim[0] = (u8)p->umin; o->lim[1] = (u8)p->vmin; o->lim[2] = (u8)p->umax; o->lim[3] = (u8)p->vmax;
            o->tex = tex; o->clut = p->clutx | p->cluty << 10;
            o->win = gpu.tw_mask_x | gpu.tw_mask_y << 5 | gpu.tw_off_x << 10 | gpu.tw_off_y << 15;
            if (feet > 0 && feet < 4096) { o->tex |= TX_PERSON; o->win |= (u32)feet << 20; }
        }
    }
    grow(&draw_dirty, gpu.clip_x1, gpu.clip_y1, gpu.clip_x2 + 1, gpu.clip_y2 + 1);
    /* the oval shadows under people and animals: a whole texture page, mixed half and half */
    if (glr_list_index >= 0 && sub == 0 && p->semi && p->textured && p->umin == 0 && p->umax == 255 && p->vmin == 0 && p->vmax == 255 && glr_nshadow < GLR_SHADOWS) {
        float *s = glr_shadow[glr_nshadow], x0 = v[0].x, x1 = x0, y0 = v[0].y, y1 = y0;
        for (k = 1; k < 3; k++) { x0 = fminf(x0, v[k].x); x1 = fmaxf(x1, v[k].x); y0 = fminf(y0, v[k].y); y1 = fmaxf(y1, v[k].y); }
        if (x1 - x0 > 4 && x1 - x0 < 100 && y1 - y0 > 2 && y1 - y0 < 60) {
            s[0] = (x0 + x1) / 2 + glr_margin; s[1] = (y0 + y1) / 2; s[2] = (x1 - x0) / 2; s[3] = (y1 - y0) / 2; glr_shadow_away[glr_nshadow] = glr_list_index * 16 + 8; glr_shadow_size[glr_nshadow] = s[2];
            if (flats_dot((x0 + x1) / 2, s[1])) { s[2] = s[3] = 1e-3f; qn -= 3; bq[bn - 1].count -= 3; }        /* a real one takes its place */
            if (!glr_nshadow || s[0] != s[-4] || s[1] != s[-3]) glr_nshadow++;      /* the second half of the same square */
        }
    } else if (glr_list_index >= 0) flats_part(v, p);
}

/* an upload or something the processor drew: the same area again, large */
void glr_upload(int x, int y, int w, int h) {
    int k, shown;
    gv_t *o;
    if (x + w > 1024) { glr_upload(0, y, x + w - 1024, h); w = 1024 - x; }
    if (y + h > 512) { glr_upload(x, 0, w, y + h - 512); h = 512 - y; }
    glr_flush();
    grow(&up_dirty, x, y, x + w, y + h);
    for (shown = 0; shown < 2; shown++) {
        int x2 = shown && x + w > SHOWN_W ? SHOWN_W : x + w, y2 = shown && y + h > SHOWN_H ? SHOWN_H : y + h;
        if (x >= x2 || y >= y2) break;
        o = add(6, x, y, x2, y2, 0, 0, shown, 0);
        for (k = 0; k < 6; k++, o++) {
            memset(o, 0, sizeof *o);
            o->x = (float)((k == 1 || k == 2 || k == 4) ? x2 : x); o->y = (float)(k == 2 || k == 4 || k == 5 ? y2 : y);
            o->w = 1; o->tex = TX_COPY;
        }
    }
    glr_flush();
}

/* something of our own in the lower half (gpu.c): only the texture changes */
void glr_own(int x, int y, int w, int h) { glr_flush(); grow(&up_dirty, x, y, x + w, y + h); }

void glr_fill(int x, int y, int w, int h, int r, int g, int b, int a) {
    if (w >= SHOWN_W && y < SHOWN_H && water_sea()) r = g = b = 0;        /* the sea's own blue behind the old sheet would shine through ours */
    float c[4] = { r / 255.0f, g / 255.0f, b / 255.0f, (float)a };
    int S = gpu_scale;
    glr_flush();
    target(0);
    gl.Enable(GL_SCISSOR_TEST); gl.Scissor(x * S, y * S, w * S, h * S);
    gl.ClearBufferfv(GL_COLOR, 0, c);
    if (x < SHOWN_W && y < SHOWN_H) {
        target(1);
        if (x == 0 && w >= SHOWN_W && glr_margin) {      /* the whole picture is wiped: the sides turn black, but in a scene they are part of it (the blue under the sea) */
            float black[4] = { 0, 0, 0, 0 };
            gl.Scissor(0, y * S, (SHOWN_W + 2 * glr_margin) * S, h * S); gl.ClearBufferfv(GL_COLOR, 0, wide_now ? c : black);
        }
        gl.Scissor((x + glr_margin) * S, y * S, (x + w > SHOWN_W ? SHOWN_W - x : w) * S, h * S);
        gl.ClearBufferfv(GL_COLOR, 0, c);
    }
    grow(&draw_dirty, x, y, x + w > 1024 ? 1024 : x + w, y + h > 512 ? 512 : y + h);
}

void glr_copy(int sx, int sy, int dx, int dy, int w, int h) {
    int S = gpu_scale;
    glr_flush();
    if (sx + w > 1024) w = 1024 - sx;
    if (dx + w > 1024) w = 1024 - dx;
    if (sy + h > 512) h = 512 - sy;
    if (dy + h > 512) h = 512 - dy;
    if (w <= 0 || h <= 0) return;
    grow(&up_dirty, dx, dy, dx + w, dy + h);
    if (dx < SHOWN_W && dy < SHOWN_H) { glr_upload(dx, dy, w, h); return; }
    if (sx + w <= SHOWN_W && sy + h <= SHOWN_H && gpu.disp_w <= SHOWN_W) {       /* a piece of the picture that is shown */
        gl.CopyImageSubData(wide_tex, GL_TEXTURE_2D, 0, (sx + glr_margin) * S, sy * S, 0, col_tex, GL_TEXTURE_2D, 0, dx * S, dy * S, 0, w * S, h * S, 1);
        return;
    }
    if (!tmp_tex) tmp_tex = make_tex(GL_RGBA8, 1024 * S, 512 * S);
    gl.CopyImageSubData(col_tex, GL_TEXTURE_2D, 0, sx * S, sy * S, 0, tmp_tex, GL_TEXTURE_2D, 0, sx * S, sy * S, 0, w * S, h * S, 1);
    gl.CopyImageSubData(tmp_tex, GL_TEXTURE_2D, 0, sx * S, sy * S, 0, col_tex, GL_TEXTURE_2D, 0, dx * S, dy * S, 0, w * S, h * S, 1);
}

/* the game starts to draw a picture (its drawing area is set) */
void glr_frame_begin(void) {
    int m = margin_wanted(), S = gpu_scale;
    float black[4] = { 0, 0, 0, 0 };
    glr_flush();
    if (m != glr_margin || glr_want_scale != S) {
        glr_margin = m; gpu_scale = S = glr_want_scale;
        if (!make_targets()) { gpu_scale = S = glr_want_scale = 1; make_targets(); }
        glr_upload(0, 0, 1024, 512);
    }
    wide_now = glr_scene_seen; memcpy(mark, mark_next, sizeof mark); nmark = nmark_next; memcpy(fwd, fwd_next, sizeof fwd); nfwd = nfwd_next; memcpy(fade, fade_next, sizeof fade); nfade = nfade_next;
    if (!smooth_mid) glr_scene_seen = nmark_next = nfwd_next = nfade_next = 0;         /* the picture between is made of the same lists: they stay for the game's own */
    if (glr_margin && shown_area(gpu.clip_x1, gpu.clip_x2 + 1, gpu.clip_y2 + 1)) {
        target(1); gl.Enable(GL_SCISSOR_TEST);
        gl.Scissor(0, gpu.clip_y1 * S, glr_margin * S, (gpu.clip_y2 + 1 - gpu.clip_y1) * S); gl.ClearBufferfv(GL_COLOR, 0, black);
        gl.Scissor((SHOWN_W + glr_margin) * S, gpu.clip_y1 * S, glr_margin * S, (gpu.clip_y2 + 1 - gpu.clip_y1) * S); gl.ClearBufferfv(GL_COLOR, 0, black);
    }
}

/* the game's main list, the one with the 3D scene, begins and ends */
void glr_scene_begin(void) {
    glr_nshadow = glr_nheld = 0; flats_begin(); weeds_begin(); stones_begin(); apples_begin(); wild_begin(); catch_begin(); cat_begin();
    glr_flush();
    target(1);
    gl.Disable(GL_SCISSOR_TEST); gl.DepthMask(1);
    gl.ClearDepth(0); gl.Clear(GL_DEPTH_BUFFER_BIT); front_new = 1;
}

/* Where two pieces of ground do not quite meet the console's whole dots hide it; drawn exactly,
 * a black slit stays open. Such a slit gets what lies beside it, of the two sides the one further away. */
static const char *HVS = "#version 450 core\nvoid main() { gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.5, 1.0); }\n";
static const char *HFS =
"#version 450 core\n"
"layout(binding=0) uniform sampler2D col; layout(binding=1) uniform sampler2D dep; uniform int u_far, u_top, u_end; out vec4 o;\n"
"void main() {\n"
"  ivec2 p = ivec2(gl_FragCoord.xy), lo = ivec2(0, u_top), hi = ivec2(textureSize(dep, 0).x, u_end) - 1; if (texelFetch(dep, p, 0).r > 0.0) discard;\n"
"  vec4 c = texelFetch(col, p, 0); if (max(c.r, max(c.g, c.b)) > 0.10) discard;\n"       /* the pond leaves no depth, but it is not black */
"  const ivec2 way[4] = ivec2[4](ivec2(0, 1), ivec2(1, 0), ivec2(1, 1), ivec2(1, -1)); int best = u_far + 1; ivec2 from = p; float deep = 0.0;\n"
"  for (int i = 0; i < 4; i++) {\n"
"    int e[2] = int[2](0, 0); float d[2] = float[2](0.0, 0.0);\n"
"    for (int s = 0; s < 2; s++) for (int k = 1; k < best; k++) {\n"
"      ivec2 q = p + way[i] * (s == 0 ? k : -k); if (any(lessThan(q, lo)) || any(greaterThan(q, hi))) break;\n"
"      float z = texelFetch(dep, q, 0).r; if (z > 0.0) { e[s] = k; d[s] = z; break; }\n"
"    }\n"
"    if (e[0] == 0 || e[1] == 0 || e[0] + e[1] > best) continue;\n"
"    int s = d[0] < d[1] ? 0 : 1; ivec2 w = way[i] * (s == 0 ? 1 : -1), q = p + w * 2 * e[s]; best = e[0] + e[1];\n"      /* depth is 4 / distance */
"    float z = texelFetch(dep, clamp(q, lo, hi), 0).r; from = z > 0.0 && abs(z - d[s]) < 0.03 * d[s] && all(lessThanEqual(q, hi)) && all(greaterThanEqual(q, lo)) ? q : p + w * e[s];\n"
/* 4 / distance changes evenly across a flat surface: go on from both sides, or from the far one alone */
"    deep = abs(d[0] - d[1]) < 0.02 * d[s] ? mix(d[0], d[1], float(e[0]) / float(e[0] + e[1])) : from == q ? 2.0 * d[s] - z : d[s];\n"
"  }\n"
"  if (from == p) discard;\n"
"  o = texelFetch(col, from, 0); gl_FragDepth = deep;\n"
"}\n";
void glr_close_gaps(int y1, int y2) {
    static GLuint p, c[2]; static int cw, ch, bad; int S = gpu_scale, w = (SHOWN_W + 2 * glr_margin) * S, h = SHOWN_H * S;
    if (!cw && getenv("HMBTN_GAPS")) bad = 1;            /* tests: the slits stay open */
    if (bad || y2 <= y1) return;
    if (!p && !(p = glr_program(HVS, HFS, "slits"))) { bad = 1; return; }
    if (w != cw || h != ch) { if (c[0]) gl.DeleteTextures(2, c); c[0] = make_tex(GL_RGBA8, w, h); c[1] = make_tex(GL_DEPTH_COMPONENT32F, w, h); cw = w; ch = h; }
    gl.CopyImageSubData(wide_tex, GL_TEXTURE_2D, 0, 0, y1 * S, 0, c[0], GL_TEXTURE_2D, 0, 0, y1 * S, 0, w, (y2 - y1) * S, 1);
    gl.CopyImageSubData(dep_tex, GL_TEXTURE_2D, 0, 0, y1 * S, 0, c[1], GL_TEXTURE_2D, 0, 0, y1 * S, 0, w, (y2 - y1) * S, 1);
    gl.BindFramebuffer(GL_FRAMEBUFFER, wide_fbo); gl.Viewport(0, 0, w, h); gl.Enable(GL_SCISSOR_TEST); gl.Scissor(0, y1 * S, w, (y2 - y1) * S);
    gl.Disable(GL_BLEND); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_ALWAYS); gl.DepthMask(1);
    gl.UseProgram(p); gl.Uniform1i(gl.GetUniformLocation(p, "u_far"), 5 * S); gl.Uniform1i(gl.GetUniformLocation(p, "u_top"), y1 * S); gl.Uniform1i(gl.GetUniformLocation(p, "u_end"), y2 * S);        /* the other of the two pictures lies right beside this one */
    gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D, c[1]); gl.ActiveTexture(GL_TEXTURE0); gl.BindTexture(GL_TEXTURE_2D, c[0]);
    gl.BindVertexArray(vao); gl.DrawArrays(GL_TRIANGLES, 0, 3); gl.Disable(GL_SCISSOR_TEST);
}

/* what the display shows, in the large copies' pixels */
static int shows, shows_y; static GLuint mid_fbo, mid_tex; static int mid_w, mid_h;
void glr_shows(int what, int y) { shows = what; shows_y = y; }
void glr_keep(int y) {          /* the half that was just drawn, put aside: the next picture is drawn over it */
    int S = gpu_scale, w = (SHOWN_W + 2 * glr_margin) * S, h = 240 * S; glr_flush();
    if (!mid_tex || w != mid_w || h != mid_h) {
        if (mid_tex) gl.DeleteTextures(1, &mid_tex); mid_tex = make_tex(GL_RGBA8, w, h); mid_w = w; mid_h = h; if (!mid_fbo) gl.GenFramebuffers(1, &mid_fbo);
        gl.BindFramebuffer(GL_FRAMEBUFFER, mid_fbo); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mid_tex, 0);
    }
    gl.CopyImageSubData(wide_tex, GL_TEXTURE_2D, 0, 0, y * S, 0, mid_tex, GL_TEXTURE_2D, 0, 0, 0, 0, w, h, 1); glr_shows(1, 0);
}
int glr_same(int y) {           /* tests: how many of its dots differ from the half at y */
    int n = mid_w * mid_h, i, k = 0; u32 *a = malloc((size_t)n * 8), *b = a + n; glr_flush(); gl.PixelStorei(GL_PACK_ALIGNMENT, 4);
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, mid_fbo); gl.ReadPixels(0, 0, mid_w, mid_h, GL_BGRA, GL_UNSIGNED_BYTE, a); gl.BindFramebuffer(GL_READ_FRAMEBUFFER, wide_fbo); gl.ReadPixels(0, y * gpu_scale, mid_w, mid_h, GL_BGRA, GL_UNSIGNED_BYTE, b);
    for (i = 0; i < n; i++) k += ((a[i] ^ b[i]) & 0xFCFCFC) != 0; free(a); return k;
}
static GLuint display_area(int *x, int *y, int *w, int *h) {
    int S = gpu_scale, wide = gpu.disp_x == 0 && gpu.disp_w == SHOWN_W;
    if (shows && wide && gpu.disp_h <= 240 && !gpu.disp_rgb24) {
        *x = 0; *y = shows == 2 ? shows_y * S : 0; *w = (SHOWN_W + 2 * glr_margin) * S; *h = gpu.disp_h * S;
        if (shows == 2) return wide_fbo; if (mid_w == *w && mid_h == 240 * S) return mid_fbo;
    }
    *x = gpu.disp_x * S; *y = gpu.disp_y * S; *w = (gpu.disp_w + (wide ? 2 * glr_margin : 0)) * S; *h = gpu.disp_h * S;
    return wide ? wide_fbo : fbo;
}
void glr_display_size(int *w, int *h) { int x, y; display_area(&x, &y, w, h); }

/* the shown area as pixels, for pictures */
int glr_read(u32 *out, int w, int h) {
    int i, x, y, aw, ah;
    glr_flush();
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, display_area(&x, &y, &aw, &ah));
    gl.ReadPixels(x, y, w, h, GL_BGRA, GL_UNSIGNED_BYTE, out);
    for (i = 0; i < w * h; i++) out[i] &= 0xFFFFFF;
    return 1;
}

/* to the window. px: a picture the processor made (movies, 4:3), or 0 for the large copies */
void glr_present(const u32 *px, int w, int h) {
    int ww, wh, vw, vh, x, y, sx = 0, sy = 0, sw = w, sh = h;
    GLuint from = 0;
    float shape = 4 / 3.0f;
    glr_flush();
    SDL_GL_GetDrawableSize(gwin, &ww, &wh);
    if (!px) { from = display_area(&sx, &sy, &sw, &sh); if (from == wide_fbo || from == mid_fbo) shape = (SHOWN_W + 2 * glr_margin) / 240.0f; }
    vw = ww; vh = (int)(ww / shape + 0.5f);
    if (vh > wh) { vh = wh; vw = (int)(wh * shape + 0.5f); }
    if (ww - vw < ww / 100) vw = ww;        /* the width goes in whole pixels of the console: no thin black lines */
    if (wh - vh < wh / 100) vh = wh;
    x = (ww - vw) / 2; y = (wh - vh) / 2;
    if (px) {
        if (w != frame_w || h != frame_h) {
            if (frame_tex) gl.DeleteTextures(1, &frame_tex);
            frame_tex = make_tex(GL_RGBA8, w, h); frame_w = w; frame_h = h;
            if (!frame_fbo) gl.GenFramebuffers(1, &frame_fbo);
            gl.BindFramebuffer(GL_FRAMEBUFFER, frame_fbo);
            gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, frame_tex, 0);
        }
        gl.BindTexture(GL_TEXTURE_2D, frame_tex);
        gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_BGRA, GL_UNSIGNED_BYTE, px);
    }
    gl.Disable(GL_SCISSOR_TEST);
    gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    gl.ClearColor(0, 0, 0, 1); gl.Clear(GL_COLOR_BUFFER_BIT);
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, px ? frame_fbo : from);
    if (px || gpu.disp_on) gl.BlitFramebuffer(sx, sy, sx + sw, sy + sh, x, y + vh, x + vw, y, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    {   /* HMBTN_WINDOWSHOT=n: what the window shows at that vertical blank, as window.raw (width, height, pixels) */
        static int at = -1; if (at < 0) at = getenv("HMBTN_WINDOWSHOT") ? atoi(getenv("HMBTN_WINDOWSHOT")) : 0;
        if (at && vblank_count >= (u32)at) {
            FILE *f = fopen("window.raw", "wb"); u32 *b = malloc((size_t)ww * wh * 4); int sz[2] = { ww, wh };
            gl.BindFramebuffer(GL_READ_FRAMEBUFFER, 0); gl.ReadPixels(0, 0, ww, wh, GL_BGRA, GL_UNSIGNED_BYTE, b);
            if (f) { fwrite(sz, 4, 2, f); fwrite(b, 4, (size_t)ww * wh, f); fclose(f); } free(b); at = 0;
        }
    }
    SDL_GL_SwapWindow(gwin);
}
