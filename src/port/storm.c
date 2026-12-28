/* A storm over the farm. The clouds make the day dark, sheets of rain drive over
 * the ground, and lightning strikes: mostly far away, now and then in sight. A
 * flash is a light of its own: for as long as it lasts it takes the sun's place
 * (sun.c), so everything throws a hard shadow away from it. The thunder comes
 * later, the later the further away it struck. */
#include <math.h>
#include "amount.h"
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include "storm.h"
#include "mirror.h"
#include "thunder.h"
#include "rain.h"
#include "wind.h"
#include "sun.h"

int port_storm = 1, port_shake = 0;
#define WEATHER 0x8007AD00u         /* 3 storm */
#define HERO 0x80071B00u            /* where the player stands: x, y, z */
#define BOLT 56                     /* pieces of one bolt */

/* every eighth picture of a storm or a blizzard the game pushes the camera's height a random bit */
void o11_800c056c_orig(void);
OVL_HOOK(11, 800c056c, weather_scroll_nudge) {
    u16 was = RD16(0x800A03A8u);
    o11_800c056c_orig();
    if (!port_shake) WR16(0x800A03A8u, was);
}

float storm_flash, storm_dir[3] = { -0.5f, -0.7f, -0.5f };
static GLuint prog, vao;

static __thread u32 dice = 0x1234567u;
static float rnd(void) { dice ^= dice << 13; dice ^= dice >> 17; dice ^= dice << 5; return (dice & 0xFFFFFF) / 16777216.0f; }

/* ------------------------------------------------------------ the ground */
static float *high; static int gw, gh; static float gx, gz, gstep;
void storm_ground(int w, int h, float x, float z, float step, const float *height, const u8 *kind) {
    int i;
    free(high); high = (float *)malloc(sizeof *high * w * h); if (high) for (i = 0; i < w * h; i++) high[i] = kind[i * 4 + 3] ? height[i] : 9999;
    gw = w; gh = h; gx = x; gz = z; gstep = step;
}
static int ground_at(float x, float z, float *y) {
    int i = (int)floorf((x - gx) / gstep), j = (int)floorf((z - gz) / gstep);
    if (!high || i < 0 || j < 0 || i >= gw || j >= gh) return 0;
    *y = high[(size_t)j * gw + i];
    return *y > -4000 && *y < 4000;
}

/* ------------------------------------------------------------ thunder */
#define LONG THUNDER_LONG
#define VOICES 4
static int inside;                  /* he is in a room */
static float *volatile clap[6];     /* 0..2 near, 3..5 far; two channels */
static struct { const float *w; int at; float vol; } voice[VOICES];
static int make_thunder(void *unused) {          /* takes a moment, so beside the game */
    int n; float *from = thunder_read(); (void)unused; if (!from) return 0;
    SDL_SetThreadPriority(SDL_THREAD_PRIORITY_LOW);
    for (n = 0; n < 6; n++) { float *w = (float *)malloc(sizeof *w * 2 * LONG); if (!w) return 0; thunder_make(n, from, w); SDL_MemoryBarrierRelease(); clap[n] = w; }
    free(from); return 0;
}
static void want_thunder(void) { static int asked; if (!asked && port_storm) { extern int timers_turbo; SDL_Thread *t = SDL_CreateThread(make_thunder, "thunder", 0); asked = 1; if (timers_turbo) SDL_WaitThread(t, 0); else SDL_DetachThread(t); } }
static volatile int bang_at = 1 << 30;     /* how long ago the last near one began */
static void thunder(int far_, float vol, float later) {
    int i, best = 0;
    for (i = 0; i < VOICES; i++) { if (!voice[i].w) { best = i; break; } if (voice[i].at > voice[best].at) best = i; }
    voice[best].w = clap[(far_ ? 3 : 0) + (int)(rnd() * 2.99f)]; SDL_MemoryBarrierAcquire(); voice[best].at = -(int)(later * 44100); voice[best].vol = vol; if (!far_ && voice[best].w) bang_at = -(int)(later * 44100);
}
void storm_sound(s16 *pcm, int frames) {
    int i, k, c; static float wall, low[2][3], bang[2048 * 2], hush = 1; float shut = inside && !outdoors() ? 1.0f : 0.0f, in_ = sound_indoors ? port_amount[VOL_INDOORS] / 100.0f : 0;
    if (frames > 2048) return;
    want_thunder();
    memset(bang, 0, sizeof(float) * 2 * frames);
    for (k = 0; k < VOICES; k++) if (voice[k].w) for (i = 0; i < frames; i++) {
        int at = voice[k].at++;
        if (at < 0) continue;
        if (at >= LONG) { voice[k].w = 0; break; }
        for (c = 0; c < 2; c++) bang[i * 2 + c] += voice[k].w[at * 2 + c] * voice[k].vol;
    }
    for (i = 0; i < frames; i++) for (wall += (shut - wall) * 0.0004f, c = 0; c < 2; c++) {       /* through a wall only the deep part of it is heard */
        float x = bang[i * 2 + c], s;
        if (!c && bang_at < 44100 * 12) {      /* after so loud a bang the rain is hardly heard for a moment */
            float t = bang_at++ / 44100.0f, to = t < 0 ? 1 : 1 - 0.60f * (t < 1.6f ? 1 : expf(-(t - 1.6f) / 1.3f)) * (1 - wall), loud = port_amount[VOL_THUNDER] / 100.0f;
            if (loud > 1) to = 1 - (1 - to) / loud;
            hush += (to - hush) * 0.004f;
        } else if (!c) hush = 1;
        low[c][0] += 0.055f * (x - low[c][0]); low[c][1] += 0.055f * (low[c][0] - low[c][1]);
        s = pcm[i * 2 + c] * hush + x + (low[c][1] * 0.62f * in_ - x) * wall; pcm[i * 2 + c] = (s16)(s > 32767 ? 32767 : s < -32768 ? -32768 : s);
    }
}

/* ------------------------------------------------------------ lightning */
static struct { int on, seen; double t0; float at[4], power[4]; int n; } hit;
static double next;
static float bolt[BOLT][8]; static int nbolt;       /* from x, y, z, width, to x, y, z, brightness */
static float struck[3];

static void branch(float x, float y, float z, float dx, float dz, float up, int n, float wide, float bright, int depth) {
    int i; float step = up / n, sx = dx, sz = dz;
    for (i = 0; i < n && nbolt < BOLT; i++) {
        float *b = bolt[nbolt++], k = depth ? 1 - 0.75f * i / n : 1;
        b[0] = x; b[1] = y; b[2] = z; b[3] = wide * k;
        x += (rnd() - 0.5f) * step * 1.25f + dx; z += (rnd() - 0.5f) * step * 1.25f + dz; y -= step * (0.75f + 0.5f * rnd());
        b[4] = x; b[5] = y; b[6] = z; b[7] = bright * k;
        dx = sx * (0.6f + 0.8f * rnd()); dz = sz * (0.6f + 0.8f * rnd());
        if (!depth && i > 1 && i < n - 2 && rnd() < 0.36f) {        /* a side arm runs down and away and ends in the air */
            float a = rnd() * 6.2832f, s = 150 + 160 * rnd(); branch(x, y, z, cosf(a) * s, sinf(a) * s, -fminf(700 + 900 * rnd(), -y * 0.7f), 5, wide * 0.42f, bright * 0.55f, 1);
        }
    }
}

/* somewhere in the upper half of the picture, not too near to the player and not on a tree or in the pond */
static int find_place(const view_t *v) {
    float eye[3]; int i, k, tries; extern int tree_near(float x, float z, float r);
    for (i = 0; i < 3; i++) eye[i] = -(v->back[i] * v->t[0] + v->back[3 + i] * v->t[1] + v->back[6 + i] * v->t[2]);
    for (tries = 0; tries < 40; tries++) {
        float s[3] = { v->x1 + (0.10f + 0.80f * rnd()) * (v->x2 - v->x1) - v->ox, v->y1 + (0.10f + 0.42f * rnd()) * (v->y2 - v->y1) - v->oy, v->h }, d[3], g, y = 0, hx = (float)(s32)RD32(HERO), hz = (float)(s32)RD32(HERO + 8);
        for (i = 0; i < 3; i++) d[i] = v->back[i] * s[0] + v->back[3 + i] * s[1] + v->back[6 + i] * s[2];
        if (d[1] < 1e-3f) continue;
        for (k = 0; k < 3; k++) { g = (y - eye[1]) / d[1]; if (!ground_at(eye[0] + d[0] * g, eye[2] + d[2] * g, &y)) break; }
        if (k < 3 || y > 20) continue;
        struck[0] = eye[0] + d[0] * g; struck[1] = y; struck[2] = eye[2] + d[2] * g;
        if (struck[1] < -40 || (s[0] + v->ox > v->x2 - 150 && s[1] + v->oy - v->y1 < 70)) continue;        /* on the ground, and not behind the clock */
        for (k = 1; k < 60; k++) { float q = g - k * 50.0f / v->h, up; if (ground_at(eye[0] + d[0] * q, eye[2] + d[2] * q, &up) && up < eye[1] + d[1] * q) break; }
        if (k < 60) continue;       /* a house stands before it */
        if (hypotf(struck[0] - hx, struck[2] - hz) < 1300 || tree_near(struck[0], struck[2], 900)) continue;
        return 1;
    }
    return 0;
}

int storm_ready(void) { return gpu_gl && port_storm && outdoors() && RD16(WEATHER) == 3; }

static void strikes(const view_t *v);
typedef struct { u32 at; int seen, n, loud, nbolt; float t[4], power[4], struck[3], dir[3], thunder[2]; } strike_t;        /* loud: how far the thunder rolls, 0 it is near */
static strike_t his_, my_; static float his_bolt[BOLT][8]; static int his_new;
void storm_hear(const void *p, u32 n) { if (n < sizeof his_) return; memcpy(&his_, p, sizeof his_); his_.n = guard_int(his_.n, 1, 4); guard_floats(his_.t, sizeof his_.t + sizeof his_.power + sizeof his_.struck + sizeof his_.dir + sizeof his_.thunder, 1e6f); if (his_.nbolt < 0 || his_.nbolt > BOLT || n != sizeof his_ + (u32)his_.nbolt * sizeof *bolt) return; memcpy(his_bolt, (const u8 *)p + sizeof his_, (u32)his_.nbolt * sizeof *bolt); guard_floats(his_bolt, sizeof his_bolt, 1e6f); his_new = 1; }
void storm_step(const view_t *v) { inside = 0; strikes(v); }
void storm_inside(void) { inside = 1; strikes(0); }
static void strikes(const view_t *v) {
    static u32 last; static int test = -2, kind, dull; double now = vblank_count / 60.0; int i, strike = 0, near_ = 0; float f = 0;
    if (test == -2) { test = -1; if (getenv("HMBTN_STRIKE")) sscanf(getenv("HMBTN_STRIKE"), "%d,%d", &test, &kind); }      /* tests: "2700,1" one strike at that blank, 1 in sight, 0 far away */
    if (vblank_count - last > 60) { hit.on = 0; next = now + 2 + 2 * rnd(); { extern int timers_turbo; dice ^= vblank_count * 2654435761u ^ (getenv("HMBTN_SEED") ? (u32)atoi(getenv("HMBTN_SEED")) * 7919u : timers_turbo ? 0 : (u32)SDL_GetPerformanceCounter()); } if (!dice) dice = 1; }      /* he has just come outside */
    if (test >= 0) strike = last < (u32)test && vblank_count >= (u32)test, near_ = kind;
    else if (mirror_led()) next = now + 2 + 2 * rnd();       /* it strikes when it does over there */
    else if (now >= next) { strike = 1; near_ = rnd() < 0.36f || dull > 2; dull = near_ ? 0 : dull + 1; next = now + 4.5f + 9.5f * rnd() * (0.4f + 0.6f * rnd()); }
    last = vblank_count;
    if (strike) {
        float a = rnd() * 6.2832f, e = (32 + 22 * rnd()) * 0.0174533f, power, near_far;
        hit.seen = v && near_ && find_place(v); if (getenv("HMBTN_STORMLOG")) rt_log("strike %u: wanted %d, in sight %d at %.0f %.0f\n", vblank_count, near_, hit.seen, struck[0], struck[2]); near_far = rnd(); power = hit.seen ? 1 : 0.62f + 0.33f * near_far;
        nbolt = 0;
        if (hit.seen) {
            float mid[3], g, l;
            for (i = 0; i < 3; i++) mid[i] = -(v->back[i] * v->t[0] + v->back[3 + i] * v->t[1] + v->back[6 + i] * v->t[2]);
            l = hypotf(mid[0] - struck[0], mid[2] - struck[2]) / 75;       /* it leans towards who looks, away from the house behind it */
            branch(struck[0], struck[1], struck[2], (mid[0] - struck[0]) / l + (rnd() - 0.5f) * 90, (mid[2] - struck[2]) / l + (rnd() - 0.5f) * 90, 6200, 24, 1, 1, 0);
            g = v->m[7] > 0.05f ? -mid[1] / v->m[7] : 9000; a = atan2f(struck[2] - mid[2] - v->m[8] * g, struck[0] - mid[0] - v->m[6] * g); e = 0.72f;
        }
        if (inside) { extern float rooms_window(float); e = (20 + 14 * rnd()) * 0.0174533f; a = rooms_window(rnd()) + (rnd() - 0.5f) * 0.9f; power = near_ ? 1 : 0.42f + 0.3f * near_far; }        /* it stands somewhere before a window */
        storm_dir[0] = cosf(a) * cosf(e); storm_dir[1] = -sinf(e); storm_dir[2] = sinf(a) * cosf(e);
        hit.on = 1; hit.t0 = now; hit.n = 2 + (rnd() < 0.45f);          /* it runs down the same way two or three times */
        for (i = 0; i < hit.n; i++) { hit.at[i] = i ? hit.at[i - 1] + 0.09f + 0.13f * rnd() : 0; hit.power[i] = power * (i ? 0.45f + 0.45f * rnd() : 0.75f + 0.25f * rnd()); }
        hit.power[(int)(rnd() * hit.n * 0.99f)] = power;
        my_.loud = !(hit.seen || (inside && near_)); my_.thunder[0] = my_.loud ? 8000 + 3600 * near_far : 25000; my_.thunder[1] = my_.loud ? 0.9f + 3.2f * (1 - near_far) : 0.02f + 0.05f * rnd(); thunder(my_.loud, my_.thunder[0], my_.thunder[1]);
        if (mirror_together()) { static u8 b[sizeof my_ + sizeof bolt]; my_.at = vblank_count; my_.seen = hit.seen; my_.n = hit.n; my_.nbolt = nbolt; memcpy(my_.t, hit.at, 16); memcpy(my_.power, hit.power, 16); memcpy(my_.struck, struck, 12); memcpy(my_.dir, storm_dir, 12); memcpy(b, &my_, sizeof my_); memcpy(b + sizeof my_, bolt, (u32)nbolt * sizeof *bolt); mirror_tell(MR_STRIKE, b, (u32)(sizeof my_ + (u32)nbolt * sizeof *bolt)); }
    }
    if (his_new) { his_new = 0; hit.on = 1; hit.seen = his_.seen; hit.n = his_.n; hit.t0 = his_.at / 60.0; memcpy(hit.at, his_.t, 16); memcpy(hit.power, his_.power, 16); memcpy(struck, his_.struck, 12); memcpy(storm_dir, his_.dir, 12); nbolt = his_.nbolt; memcpy(bolt, his_bolt, (u32)nbolt * sizeof *bolt); thunder(his_.loud, his_.thunder[0], his_.thunder[1]); }
    if (hit.on) {
        float t = (float)(now - hit.t0);
        for (i = 0; i < hit.n; i++) if (t >= hit.at[i]) { float k = hit.power[i] * (0.68f * expf(-(t - hit.at[i]) / 0.085f) + 0.32f * expf(-(t - hit.at[i]) / 0.38f)); if (k > f) f = k; }
        if (t > hit.at[hit.n - 1] + 1.9f) hit.on = 0;
    }
    if (port_amount[AM_LIGHTNING] != 100) f *= AMT(LIGHTNING);
    storm_flash = f < 0.004f ? 0 : f;
}

/* ------------------------------------------------------------ drawing */
static const char *VS = "#version 450 core\nvoid main() { gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.5, 1.0); }\n";
/* the picture is multiplied with the second colour, and the first is added */
static const char *FS =
"#version 450 core\n"
"layout(binding=1) uniform sampler2D u_depth; layout(binding=2) uniform sampler2D u_front; layout(binding=4) uniform sampler2D u_gust; layout(binding=6) uniform sampler2D u_kind; uniform vec4 u_map;\n"
"uniform mat3 u_r; uniform vec3 u_t, u_p, u_org; uniform vec4 u_gale, u_strike; uniform vec3 u_gloom; uniform vec2 u_blow; uniform float u_flash;\n"      /* u_gale: direction, seconds, strength; u_strike: where, and is it in sight */
"uniform vec4 u_bolt[112]; uniform int u_bolts;\n"
"layout(location=0, index=0) out vec4 o; layout(location=0, index=1) out vec4 times;\n"
"void main() {\n"
"  ivec2 px = ivec2(gl_FragCoord.xy) + ivec2(u_org.xy); float d = texelFetch(u_depth, px, 0).r, z, front = texelFetch(u_front, ivec2(gl_FragCoord.xy), 0).r;\n"
"  bool leaf = front > 0.0 && (d <= 0.0 || 4.0 / front < 4.0 / d - 150.0); if (leaf) d = front;\n"       /* the tree is not in the game's own picture */
"  z = d > 0.0 ? 4.0 / d : 1e6;\n"
"  vec2 at = (vec2(px) + 0.5) / u_org.z, s = at - u_p.xy; vec3 eye = -inverse(u_r) * u_t, ray = inverse(u_r) * vec3(s / u_p.z, 1.0), w = eye + ray * (d > 0.0 ? z : -eye.y / max(ray.y, 0.05));\n"
"  float land = d > 0.0 ? 1.0 : texture(u_kind, (w.xz - u_map.xy) * u_map.zw).g;\n"
"  vec3 add = vec3(0.0), mul = u_gloom;\n"
/* sheets of rain: wide across the wind, short along it, and fast */
"  vec2 a = vec2(dot(w.xz, u_gale.xy), dot(w.xz, vec2(-u_gale.y, u_gale.x)));\n"
"  float n = texture(u_gust, vec2((a.x - w.y * 0.5) / 5200.0 - u_blow.x, a.y / 15000.0)).r * 0.62 + texture(u_gust, vec2((a.x - w.y * 0.5) / 1900.0 - u_blow.y, a.y / 6100.0 + 0.31)).g * 0.38;\n"
"  float sheet = smoothstep(0.46, 0.80, n) * land;\n"
"  add += vec3(0.50, 0.57, 0.66) * (0.020 + 0.17 * sheet) * (0.55 * dot(u_gloom, vec3(0.45)) + 0.9 * u_flash) * land; mul *= 1.0 - 0.16 * sheet;\n"
"  add += vec3(0.62, 0.62, 0.86) * (leaf ? 0.04 : 0.13) * u_flash * land;\n"
"  if (u_bolts > 0) {\n"
"    float core = 0.0, glow = 0.0, hits = (u_r * u_strike.xyz + u_t).z;\n"
"    for (int i = 0; i < u_bolts; i++) {\n"
"      vec4 p = u_bolt[i * 2], q = u_bolt[i * 2 + 1]; if (q.w <= 0.0) continue;\n"          /* both in the picture's dots, z the distance */
"      vec2 e = q.xy - p.xy; float k = clamp(dot(at - p.xy, e) / max(dot(e, e), 1e-4), 0.0, 1.0), r = distance(at, p.xy + e * k), wide = p.w;\n"
"      if (leaf ? hits < z : mix(p.z, q.z, k) < z + 260.0) core = max(core, q.w * (1.0 - smoothstep(wide * 0.75, wide * 0.75 + 0.60, r)));\n"
"      glow = max(glow, q.w * (0.40 * exp(-r / (1.2 + 1.6 * wide)) + 0.20 * exp(-r / (8.0 + 14.0 * wide))));\n"
"    }\n"
"    float f = min(u_flash * 1.5, 1.0); add += vec3(0.62, 0.72, 1.0) * glow * f * (leaf && hits > z ? 0.25 : 1.0) + vec3(0.95, 0.97, 1.0) * core * f;\n"
/* where it goes into the ground it lights up what is around */
"    float r = distance(w, u_strike.xyz); add += vec3(0.62, 0.70, 0.95) * land * u_flash * (leaf ? 0.15 : 1.0) * (0.42 * exp(-r / 240.0) + 0.10 * exp(-r / 1000.0));\n"
"  }\n"
"  o = vec4(add, 0.0); times = vec4(mul, 1.0);\n"
"}\n";

/* A bolt in sight is a lamp as tall as the sky: it lights what is around it, most what
 * faces it and is near, and not what stands in the shadow. */
static const char *LAMP =
"#version 450 core\n"
"layout(binding=1) uniform sampler2D u_depth; layout(binding=2) uniform sampler2D u_front; uniform mat3 u_r; uniform vec3 u_t, u_p, u_org, u_strike; uniform float u_flash; out vec4 o;\n"
SUN_GLSL
"uniform vec2 u_far; float away(ivec2 px) { ivec2 q = clamp(px, ivec2(u_org.xy), ivec2(u_far) - 1), k = px - q; float d = texelFetch(u_depth, q, 0).r;\n"        /* past the edge of the picture lies the other frame: there the surface goes on as it came (4 / distance changes evenly) */
"  if (k != ivec2(0) && d > 0.0) { float e = texelFetch(u_depth, q - sign(k), 0).r; if (e > 0.0) d = max(d + (d - e) * float(abs(k.x) + abs(k.y)), 1e-5); } return d > 0.0 ? 4.0 / d : 1e6; }\n"
"vec3 seen(ivec2 px, float z) { vec2 s = (vec2(px) + 0.5) / u_org.z - u_p.xy; return vec3(s * z / u_p.z, z); }\n"
"void main() {\n"
"  ivec2 px = ivec2(gl_FragCoord.xy) + ivec2(u_org.xy); float z = away(px), front = texelFetch(u_front, ivec2(gl_FragCoord.xy), 0).r; bool leaf = front > 0.0 && 4.0 / front < z - 150.0; if (z > 9e5 && !leaf) discard;\n"
"  vec3 c = seen(px, leaf ? 4.0 / front : z), w = inverse(u_r) * (c - u_t), to = u_strike - w; to.y = min(to.y, 0.0) - 420.0; float r = length(to.xz); to = normalize(to);\n"
"  float zl = away(px - ivec2(1, 0)), zr = away(px + ivec2(1, 0)), zu = away(px - ivec2(0, 1)), zd = away(px + ivec2(0, 1));\n"
"  vec3 dx = abs(zr - z) < abs(zl - z) ? seen(px + ivec2(1, 0), zr) - c : c - seen(px - ivec2(1, 0), zl), dy = abs(zd - z) < abs(zu - z) ? seen(px + ivec2(0, 1), zd) - c : c - seen(px - ivec2(0, 1), zu);\n"
"  vec3 n = cross(dy, dx); n = dot(n, n) > 0.0 ? normalize(n) : vec3(0.0, 0.0, -1.0); if (dot(n, c) > 0.0) n = -n; n = transpose(u_r) * n;\n"
"  bool card = (zl == z || zr == z) && (zu == z || zd == z);\n"       /* people and small things are flat pictures: they have no side that faces away */
"  float faces = leaf ? 0.42 : card ? 0.75 : 0.12 + 0.88 * smoothstep(-0.05, 0.75, dot(n, to));\n"
"  float turn = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) * 6.2832, k = 0.0;\n"
"  if (u_sunk.x > 0.5) k = leaf ? sun_shadow(w + to * 60.0, vec3(0.0), turn, 12) : max(sun_shadow(w + (card ? to * 40.0 : n * 9.0), card ? vec3(0.0) : n, turn, 12), sun_cards(w + to * (card ? 320.0 : 4.0), turn, 12));\n"
"  float light = u_flash * faces * (1.0 - 0.85 * k) * (0.85 / (1.0 + r * r / 1.5e6) + 0.12);\n"
"  o = vec4(0.5 + 0.5 * min(light * vec3(0.90, 0.92, 1.0), 1.0), 1.0);\n"       /* the blending doubles it */
"}\n";
static void lamp_draw(const view_t *v) {
    static GLuint p; static int bad;
    if (bad || !(hit.on && hit.seen) || storm_flash < 0.01f) return;
    if (!p) { p = glr_program(VS, LAMP, "storm lamp"); if (!p) { bad = 1; return; } }
    gl.UseProgram(p); if (sun_ready()) sun_uniforms(p); else gl.Uniform4f(gl.GetUniformLocation(p, "u_sunk"), 0, 1, 1, 1);
    gl.UniformMatrix3fv(gl.GetUniformLocation(p, "u_r"), 1, 1, v->m); gl.Uniform3f(gl.GetUniformLocation(p, "u_t"), v->t[0], v->t[1], v->t[2]);
    gl.Uniform3f(gl.GetUniformLocation(p, "u_p"), v->ox, v->oy, v->h); gl.Uniform3f(gl.GetUniformLocation(p, "u_org"), v->x1 * v->s, v->y1 * v->s, v->s); gl.Uniform2f(gl.GetUniformLocation(p, "u_far"), (float)(v->x2 * v->s), (float)(v->y2 * v->s));
    gl.Uniform3f(gl.GetUniformLocation(p, "u_strike"), struck[0], struck[1], struck[2]); gl.Uniform1f(gl.GetUniformLocation(p, "u_flash"), fminf(storm_flash * 1.3f, 1));
    gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D, glr_depth()); gl.ActiveTexture(GL_TEXTURE0);
    gl.Disable(GL_DEPTH_TEST); gl.DepthMask(0); gl.Enable(GL_BLEND); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_DST_COLOR, GL_SRC_COLOR, GL_ZERO, GL_ONE);
    gl.BindVertexArray(vao); gl.DrawArrays(GL_TRIANGLES, 0, 3);
    gl.Disable(GL_BLEND); gl.DepthMask(1);
}

static float smooth(float a, float b, float x) { x = (x - a) / (b - a); x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }
void storm_draw(const view_t *v, GLuint fbo) {
    static float run[2]; static u32 last; static int bad; static const float gloom[2][3] = { { 0.84f, 0.86f, 0.90f }, { 0.70f, 0.73f, 0.78f } };
    float dt = (vblank_count - last > 30 ? 30 : vblank_count - last) / 60.0f, c[3]; int i, k; GLint u;
    float t = (float)((s16)RD16(0x80070CF8u) * 60 + (s16)RD16(0x80070CFAu)), day = smooth(290, 390, t) * (1 - smooth(1010, 1110, t));       /* at night it is dark already */
    if (bad) return;
    if (!prog) { prog = glr_program(VS, FS, "storm"); if (!prog) { bad = 1; return; } gl.GenVertexArrays(1, &vao); }
    last = vblank_count; run[0] = fmodf(run[0] + dt * 3300 / 5200, 64); run[1] = fmodf(run[1] + dt * 4300 / 1900, 64);
    for (i = 0; i < 3; i++) { c[i] = gloom[0][i] + (gloom[1][i] - gloom[0][i]) * day; c[i] += (1 - c[i]) * fminf(storm_flash * 1.1f, 1) * 0.92f; }
    {   /* how far away everything is by now, the tree and the grass too */
        static GLuint near_, nfbo; static int nw, nh; int w = (v->x2 - v->x1) * v->s, h = (v->y2 - v->y1) * v->s;
        if (!nfbo) gl.GenFramebuffers(1, &nfbo);
        if (w != nw || h != nh) {
            if (near_) gl.DeleteTextures(1, &near_);
            gl.GenTextures(1, &near_); gl.BindTexture(GL_TEXTURE_2D, near_); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH_COMPONENT32F, w, h);
            gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            gl.BindFramebuffer(GL_FRAMEBUFFER, nfbo); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, near_, 0); nw = w; nh = h;
        }
        gl.BindFramebuffer(GL_READ_FRAMEBUFFER, fbo); gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, nfbo); gl.BlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
        gl.BindFramebuffer(GL_FRAMEBUFFER, fbo); gl.ActiveTexture(GL_TEXTURE2); gl.BindTexture(GL_TEXTURE_2D, near_); gl.ActiveTexture(GL_TEXTURE0);
    }
    gl.Viewport(0, 0, (v->x2 - v->x1) * v->s, (v->y2 - v->y1) * v->s);
    lamp_draw(v);
    gl.UseProgram(prog); wind_uniforms(prog); rain_kind(prog);
    gl.UniformMatrix3fv(gl.GetUniformLocation(prog, "u_r"), 1, 1, v->m); gl.Uniform3f(gl.GetUniformLocation(prog, "u_t"), v->t[0], v->t[1], v->t[2]);
    gl.Uniform3f(gl.GetUniformLocation(prog, "u_p"), v->ox, v->oy, v->h); gl.Uniform3f(gl.GetUniformLocation(prog, "u_org"), v->x1 * v->s, v->y1 * v->s, v->s);
    gl.Uniform4f(gl.GetUniformLocation(prog, "u_gale"), wind_dir[0], wind_dir[1], 0, wind_strength); gl.Uniform2f(gl.GetUniformLocation(prog, "u_blow"), run[0], run[1]);
    gl.Uniform3f(gl.GetUniformLocation(prog, "u_gloom"), c[0], c[1], c[2]); gl.Uniform1f(gl.GetUniformLocation(prog, "u_flash"), storm_flash);
    gl.Uniform4f(gl.GetUniformLocation(prog, "u_strike"), struck[0], struck[1], struck[2], (float)hit.seen);
    u = gl.GetUniformLocation(prog, "u_bolts");
    if (hit.on && hit.seen && storm_flash > 0.01f) {
        static float seg[BOLT * 2][4];
        for (i = 0; i < nbolt; i++) for (k = 0; k < 2; k++) {
            const float *b = &bolt[i][k * 4]; float p[3], *o = seg[i * 2 + k]; int j;
            for (j = 0; j < 3; j++) p[j] = v->m[j * 3] * b[0] + v->m[j * 3 + 1] * b[1] + v->m[j * 3 + 2] * b[2] + v->t[j];
            if (p[2] < 900) { seg[i * 2 + 1][3] = 0; o[0] = o[1] = o[2] = 0; if (!k) o[3] = 0; continue; }
            o[0] = v->ox + p[0] * v->h / p[2]; o[1] = v->oy + p[1] * v->h / p[2]; o[2] = p[2]; o[3] = b[3] * (k ? 1 : 1.25f);
        }
        for (i = 0; i < nbolt; i++) if (seg[i * 2][2] == 0) seg[i * 2 + 1][3] = 0;
        gl.Uniform4fv(gl.GetUniformLocation(prog, "u_bolt"), nbolt * 2, seg[0]); gl.Uniform1i(u, nbolt);
    } else gl.Uniform1i(u, 0);
    gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D, glr_depth()); gl.ActiveTexture(GL_TEXTURE0);
    gl.Disable(GL_DEPTH_TEST); gl.DepthMask(0); gl.Enable(GL_BLEND); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_ONE, 0x88F9 /* the second colour */, GL_ZERO, GL_ONE);
    gl.BindVertexArray(vao); gl.DrawArrays(GL_TRIANGLES, 0, 3);
    gl.Disable(GL_BLEND); gl.DepthMask(1);
}
