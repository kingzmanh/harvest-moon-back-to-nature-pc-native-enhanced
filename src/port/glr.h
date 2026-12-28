/* glr.c: the picture on the graphics card */
#pragma once
#include <stdlib.h>
#include "port.h"
#include <GL/glcorearb.h>

#define GL_FUNCS(X) \
    X(const GLubyte *, GetString, (GLenum)) X(void, GetIntegerv, (GLenum, GLint *)) X(void, DebugMessageCallback, (GLDEBUGPROC, const void *)) \
    X(void, Enable, (GLenum)) X(void, Disable, (GLenum)) X(void, Viewport, (GLint, GLint, GLsizei, GLsizei)) X(void, Scissor, (GLint, GLint, GLsizei, GLsizei)) \
    X(void, Clear, (GLbitfield)) X(void, ClearColor, (GLfloat, GLfloat, GLfloat, GLfloat)) X(void, ClearDepth, (GLdouble)) X(void, ClearBufferfv, (GLenum, GLint, const GLfloat *)) \
    X(void, ClipControl, (GLenum, GLenum)) X(void, DepthFunc, (GLenum)) X(void, DepthMask, (GLboolean)) \
    X(void, BlendFuncSeparate, (GLenum, GLenum, GLenum, GLenum)) X(void, BlendEquationSeparate, (GLenum, GLenum)) \
    X(GLuint, CreateShader, (GLenum)) X(void, ShaderSource, (GLuint, GLsizei, const GLchar *const *, const GLint *)) X(void, CompileShader, (GLuint)) \
    X(void, GetShaderiv, (GLuint, GLenum, GLint *)) X(void, GetShaderInfoLog, (GLuint, GLsizei, GLsizei *, GLchar *)) \
    X(GLuint, CreateProgram, (void)) X(void, AttachShader, (GLuint, GLuint)) X(void, LinkProgram, (GLuint)) X(void, UseProgram, (GLuint)) \
    X(void, GetProgramiv, (GLuint, GLenum, GLint *)) X(void, GetProgramInfoLog, (GLuint, GLsizei, GLsizei *, GLchar *)) \
    X(GLint, GetUniformLocation, (GLuint, const GLchar *)) X(void, Uniform1i, (GLint, GLint)) X(void, Uniform1f, (GLint, GLfloat)) \
    X(void, Uniform4f, (GLint, GLfloat, GLfloat, GLfloat, GLfloat)) X(void, Uniform4fv, (GLint, GLsizei, const GLfloat *)) X(void, GenQueries, (GLsizei, GLuint *)) X(void, BeginQuery, (GLenum, GLuint)) X(void, EndQuery, (GLenum)) X(void, GetQueryObjectui64v, (GLuint, GLenum, GLuint64 *)) \
    X(void, Uniform3f, (GLint, GLfloat, GLfloat, GLfloat)) X(void, UniformMatrix3fv, (GLint, GLsizei, GLboolean, const GLfloat *)) \
    X(void, GenTextures, (GLsizei, GLuint *)) X(void, DeleteTextures, (GLsizei, const GLuint *)) X(void, BindTexture, (GLenum, GLuint)) X(void, ActiveTexture, (GLenum)) \
    X(void, TexStorage2D, (GLenum, GLsizei, GLenum, GLsizei, GLsizei)) X(void, TexSubImage2D, (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *)) X(void, TexSubImage3D, (GLenum, GLint, GLint, GLint, GLint, GLsizei, GLsizei, GLsizei, GLenum, GLenum, const void *)) \
    X(void, TexParameteri, (GLenum, GLenum, GLint)) X(void, GenerateMipmap, (GLenum)) X(void, PixelStorei, (GLenum, GLint)) X(void, ReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *)) \
    X(void, CopyImageSubData, (GLuint, GLenum, GLint, GLint, GLint, GLint, GLuint, GLenum, GLint, GLint, GLint, GLint, GLsizei, GLsizei, GLsizei)) \
    X(void, GenFramebuffers, (GLsizei, GLuint *)) X(void, BindFramebuffer, (GLenum, GLuint)) X(void, FramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint)) \
    X(GLenum, CheckFramebufferStatus, (GLenum)) X(void, BlitFramebuffer, (GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum)) \
    X(void, GenVertexArrays, (GLsizei, GLuint *)) X(void, BindVertexArray, (GLuint)) X(void, GenBuffers, (GLsizei, GLuint *)) X(void, BindBuffer, (GLenum, GLuint)) \
    X(void, BufferData, (GLenum, GLsizeiptr, const void *, GLenum)) X(void, EnableVertexAttribArray, (GLuint)) X(void, VertexAttribDivisor, (GLuint, GLuint)) \
    X(void, VertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void *)) X(void, VertexAttribIPointer, (GLuint, GLint, GLenum, GLsizei, const void *)) \
    X(void, DrawArrays, (GLenum, GLint, GLsizei)) X(void, DrawElements, (GLenum, GLsizei, GLenum, const void *)) X(void, Uniform1fv, (GLint, GLsizei, const GLfloat *)) X(void, Uniform2f, (GLint, GLfloat, GLfloat)) X(void, Uniform2fv, (GLint, GLsizei, const GLfloat *)) X(void, Uniform3fv, (GLint, GLsizei, const GLfloat *)) X(void, TexStorage3D, (GLenum, GLsizei, GLenum, GLsizei, GLsizei, GLsizei)) X(void, FramebufferTextureLayer, (GLenum, GLenum, GLuint, GLint, GLint)) X(void, DrawArraysInstancedBaseInstance, (GLenum, GLint, GLsizei, GLsizei, GLuint)) \
    X(void, DrawBuffers, (GLsizei, const GLenum *)) \
    X(void, DrawElementsBaseVertex, (GLenum, GLsizei, GLenum, const void *, GLint)) X(void, DrawElementsInstancedBaseInstance, (GLenum, GLsizei, GLenum, const void *, GLsizei, GLuint)) \
    X(void, TexStorage2DMultisample, (GLenum, GLsizei, GLenum, GLsizei, GLsizei, GLboolean))

typedef struct {
#define X(ret, name, args) ret (APIENTRY *name) args;
    GL_FUNCS(X)
#undef X
} glfn_t;
extern glfn_t gl;

/* Where he is. The area's data in memory: the place, and flags that every room, cave and mine floor has.
 * Only the farm program (overlay 11) has areas; the dream of the old farm (54) keeps its own look. */
#define AREA_PLACE 0x8009F78Eu
#define AREA_FLAGS 0x8009F794u
#define AREA_MAP 0x800A046Cu      /* its number: place and season, or one of the festivals: 222 horse race, 223 cooking, 224 chickens, 225 tomatoes, 226 harvest, 227 dog race, 228 bonfire, 229 sunrise on the summit */
#define FARM_LOADED (RD32(0x800B7E20u) == 6)
static inline int outdoors(void) { int p = RD16(AREA_PLACE); return p && p != 54 && !(RD16(AREA_FLAGS) & 0x9000) && FARM_LOADED; }
static inline int in_play(void) { int p = RD16(AREA_PLACE); return p && p != 54 && FARM_LOADED; }        /* outdoors or in: wherever he can carry something */
static inline int on_mountain(void) { int p = RD16(AREA_PLACE); return (p >= 12 && p <= 15) || p == 44 || p == 52; }       /* its ground is not level: spring, lake, slope, hilltop, beach, forest */
float land_height(float x, float z, float near_);        /* the ground there, when it is about as high as near_ (else near_) */
void land_range(float *top, float *low);        /* the heights that are in sight around him, y points down (grass.c) */
static inline int on_farm(void) { return RD16(AREA_PLACE) == 1; }
#define GLR_NEAR 4.0f       /* depth buffer = GLR_NEAR / distance */
typedef struct { float x, y, z, u, v; int r, g, b; } glr_vtx_t;
typedef struct { int textured, raw, semi, semi_mode, tpx, tpy, depth, clutx, cluty, umin, umax, vmin, vmax;  int area; /* 1 a face of the area itself, 2 of a door, 3 of another thing in it */ } glr_prim_t;

extern int glr_list_index;
#define GLR_SHADOWS 24
#define GLR_HELD 8
extern float glr_held[GLR_HELD][5]; extern int glr_nheld; extern u32 glr_held_last;      /* the pictures in his hands that ours take the place of: left, top, right, bottom, how far away */
extern float glr_shadow[GLR_SHADOWS][4]; extern float glr_shadow_away[GLR_SHADOWS], glr_shadow_size[GLR_SHADOWS]; extern int glr_nshadow;   /* this scene's oval shadows: centre and half size in pixels of the wide picture */
void glr_attributes(void);
int glr_init(void *window);
GLuint glr_program(const char *vs, const char *fs, const char *what);
GLuint glr_shown_fbo(void);          /* the pictures that are shown: VRAM 0..319 x 0..479, glr_margin more on each side */
GLuint glr_shown_tex(void);
GLuint glr_depth(void);
GLuint glr_vram(void);               /* the console's texture memory, 16 bits a dot */
void glr_triangle(const glr_vtx_t *v, const glr_prim_t *p, int filt);
void glr_upload(int x, int y, int w, int h);
void glr_fill(int x, int y, int w, int h, int r, int g, int b, int a);
void glr_copy(int sx, int sy, int dx, int dy, int w, int h);
void glr_scene_begin(void);
extern int glr_inner; void glr_close_gaps(int y1, int y2);     /* thin slits in the scene, in lines of the picture */
void glr_frame_begin(void);
void glr_mark(u32 from, u32 to, int kind);
void glr_display_size(int *w, int *h);
void glr_present(const u32 *px, int w, int h);
extern int glr_margin, glr_want_scale, glr_scene_seen, port_widescreen;
int glr_read(u32 *out, int w, int h);
void glr_own(int x, int y, int w, int h); int coop_sparks(const glr_prim_t *p);        /* player 2 (coop.c) */
void glr_forward(u32 from, u32 to, float a, float b, float feet); void person_forward(u32 from, u32 to, const s32 *at); void glr_fade(u32 from, u32 to, int gone); int glr_faded(void);       /* a person's picture: what is below his feet lies on the ground (glr.c, coop.c) */
