/* A rainbow. Not often: only on the clear morning after a day of rain or storm, and not on
 * every one of these. It stands at one place of the land (it does not come along with the
 * player), fades in after dawn, sinks while the sun climbs and is gone by half past ten. */
#include <math.h>
#include "amount.h"
#include <stdlib.h>
#include <string.h>
#include "rainbow.h"
#include "fog.h"
#include "wings.h"

int port_rainbow = 1;
#define WEATHER    0x8007AD00u      /* 0 clear */
#define YEAR       0x80070CF0u
#define SEASON     0x80070CF2u
#define DAY        0x80070CF4u
#define HOUR       0x80070CF8u
#define MINUTE     0x80070CFAu
#define HE_X       0x80071B00u
#define HE_Z       0x80071B08u
#define CHANCE     70               /* of 100 mornings after rain */

/* where it stands in the open places (in the town it looks like a hoop on the pavement): the middle of its foot, how high the ground is there, how wide it is */
static const struct { int place; float x, y, z, wide; } SPOT[] = {
    { 1, -3150, 0, 4900, 1700 }, { 44, -500, 300, 850, 1700 }, { 15, -12000, 2700, 8000, 2100 }, { 14, -9300, 0, 5900, 1800 }, { 13, -8300, -1536, 8000, 1600 }, { 12, -9300, -1825, 9100, 1500 },
};
static float bow[4], bowr[4]; static int always = -1, asked;

static float smooth(float a, float b, float x) { x = (x - a) / (b - a); x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }
static u32 mix32(u32 x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ x >> 16; }

int rainbow_ready(void) { return gpu_gl && port_rainbow && outdoors() && !RD16(WEATHER); }
void rainbow_step(void) {
    static float minute = -1; static u32 last; u32 b = vblank_count - last; int i, place = RD16(AREA_PLACE), day = (s16)RD16(YEAR) * 120 + (RD16(SEASON) & 3) * 30 + (s16)RD16(DAY); float t, k, behind; const char *at = getenv("HMBTN_BOWAT");
    last = vblank_count; bow[3] = 0;
    if (always < 0) { always = getenv("HMBTN_RAINBOWDAY") ? atoi(getenv("HMBTN_RAINBOWDAY")) : 0; asked = getenv("HMBTN_BOWLOG") != 0; }       /* tests: 1 every clear morning, 2 every one after rain */
    if (asked && vblank_count % 240 < 2) { int d, n = 0; for (d = 0; d < 1200; d++) n += (int)(mix32((u32)d * 2654435761u + 4711) % 100) < CHANCE; rt_log("rainbow: day %d, sky %d, wet yesterday %d, dice %d (%d of 1200 days pass)\n", day, RD16(WEATHER), fog_wet_yesterday(), (int)(mix32((u32)day * 2654435761u + 4711) % 100), n); }
    if (!rainbow_ready() || (RD16(SEASON) & 3) == 3 /* snow, no rain */ || (always != 1 && !fog_wet_yesterday()) || (!always && (int)(mix32((u32)day * 2654435761u + 4711) % 100) >= CHANCE)) { minute = -1; return; }
    t = (float)((s16)RD16(HOUR) * 60 + (s16)RD16(MINUTE)); if (minute < 0 || fabsf(t - minute) > 15) minute = t; else minute += (t - minute) * (1 - powf(0.985f, b > 600 ? 600 : (float)b)); t = minute;        /* the clock goes in steps */
    k = smooth(355, 400, t) * (1 - smooth(540, 630, t)) * (1 - 0.85f * (fog_now > 1 ? 1 : fog_now)); if (k <= 0.004f) return;
    for (i = 0; i < (int)(sizeof SPOT / sizeof *SPOT) && SPOT[i].place != place; i++) ;
    if (i == (int)(sizeof SPOT / sizeof *SPOT)) return;
    bow[0] = SPOT[i].x; bow[1] = SPOT[i].y; bow[2] = SPOT[i].z; bowr[0] = SPOT[i].wide; if (at) sscanf(at, "%f,%f,%f,%f", &bow[0], &bow[1], &bow[2], &bowr[0]);
    bowr[1] = bowr[0] * (0.36f + 0.34f * smooth(360, 640, t)); bowr[2] = (vblank_count % 1000000) / 60.0f;
    behind = (((s32)RD32(HE_X) - bow[0]) * -0.70711f + ((s32)RD32(HE_Z) - bow[2]) * 0.70711f); bow[3] = k * (1 - 0.75f * smooth(-150, 900, behind)) * AMT(RAINBOW);       /* nobody gets to its foot */
    if (asked && vblank_count % 60 < 2) rt_log("rainbow: %.2f at %.0f,%.0f,%.0f, he is %.0f from it at %d,%d,%d, minute %.0f\n", bow[3], bow[0], bow[1], bow[2], -behind, (s32)RD32(HE_X), (s32)RD32(0x80071B04u), (s32)RD32(HE_Z), t);
}
void rainbow_uniforms(GLuint p) { gl.Uniform4fv(gl.GetUniformLocation(p, "u_bow"), 1, bow); gl.Uniform4fv(gl.GetUniformLocation(p, "u_bowr"), 1, bowr); }

static const char *VS =
"#version 450 core\n"
"uniform mat3 u_r; uniform vec3 u_t, u_p; uniform vec4 u_bow, u_bowr; out vec3 f_w; out float f_z;\n"
"void main() {\n"
"  vec2 c = vec2(gl_VertexID & 1, gl_VertexID >> 1); float side = (c.x * 2.0 - 1.0) * 1.26 * u_bowr.x; f_w = u_bow.xyz + vec3(0.70711 * side, -c.y * 1.42 * u_bowr.x, 0.70711 * side);\n"
"  vec3 v = u_r * f_w + u_t; f_z = v.z; gl_Position = vec4((u_p.xy * v.z + v.xy * u_p.z) / vec2(512.0, 256.0) - v.z, 4.0, v.z);\n"
"}\n";
static const char *FS =
"#version 450 core\n"
RAINBOW_GLSL
"in vec3 f_w; in float f_z; layout(binding=1) uniform sampler2D u_depth; out vec4 o;\n"
"void main() {\n"
"  float z = texelFetch(u_depth, clamp(ivec2(gl_FragCoord.xy), ivec2(0), textureSize(u_depth, 0) - 1), 0).r; z = z > 0.0 ? 4.0 / z : 1e6; if (z < f_z) discard;\n"
"  vec4 c = bow_at(f_w - vec3(-0.70711, 0.0, 0.70711), vec3(-0.70711, 0.0, 0.70711)) * smoothstep(0.0, 260.0, z - f_z); if (c.a < 0.002 && c.g < 0.002) discard;\n"
"  o = vec4(c.rgb * 0.56, c.a);\n"
"}\n";
void rainbow_draw(const view_t *v, GLuint fbo, int w, int h) {
    static GLuint prog, vao, t_dep, dfbo; static int W, H, bad;
    if (bow[3] <= 0.004f || bad) return;
    if (!prog) { prog = glr_program(VS, FS, "rainbow"); if (!prog) { bad = 1; return; } gl.GenVertexArrays(1, &vao); gl.GenFramebuffers(1, &dfbo); }
    if (w != W || h != H) {
        if (t_dep) gl.DeleteTextures(1, &t_dep);
        gl.GenTextures(1, &t_dep); gl.BindTexture(GL_TEXTURE_2D, t_dep); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH_COMPONENT32F, w, h); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl.BindFramebuffer(GL_FRAMEBUFFER, dfbo); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, t_dep, 0); W = w; H = h;
    }
    gl.Disable(GL_SCISSOR_TEST); gl.DepthMask(1); gl.BindFramebuffer(GL_READ_FRAMEBUFFER, fbo); gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, dfbo); gl.BlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    gl.BindFramebuffer(GL_FRAMEBUFFER, fbo);
    gl.Viewport(-v->x1 * v->s, -v->y1 * v->s, 1024 * v->s, 512 * v->s); gl.Disable(GL_DEPTH_TEST); gl.DepthMask(0); gl.Enable(GL_BLEND); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    gl.UseProgram(prog); gl.BindVertexArray(vao); rainbow_uniforms(prog);
    gl.UniformMatrix3fv(gl.GetUniformLocation(prog, "u_r"), 1, 1, v->m); gl.Uniform3f(gl.GetUniformLocation(prog, "u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(gl.GetUniformLocation(prog, "u_p"), v->ox, v->oy, v->h);
    gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D, t_dep); gl.ActiveTexture(GL_TEXTURE0);
    gl.DrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    gl.Disable(GL_BLEND); gl.DepthMask(1); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL);
}
