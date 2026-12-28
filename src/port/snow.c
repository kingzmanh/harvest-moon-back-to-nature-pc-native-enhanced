/* Winter on the farm. The ground gets a surface of its own, a net that follows
 * the area's ground and lies a hand higher: waves the wind has made, drifts
 * along the walls, and the tracks of everybody who walks there. Tracks are kept
 * in a picture of the whole farm, seen from above; they stay until fresh snow
 * has filled them or the day is over. The snow that falls is made like the rain
 * (rain.c): flakes that swing in the wind and lie down on what is below. */
#include <math.h>
#include "amount.h"
#include <stddef.h>
#include <string.h>
#include <SDL.h>
#include "lumber.h"
#include "smoke.h"
#include "hide.h"
#include "tracks.h"
#include "snow.h"
#include "blizzard.h"
#include "flats.h"
#include "sand.h"
#include "mud.h"
#include "wind.h"
#include "rain.h"
#include "storm.h"
#include "water.h"
#include "critters.h"
#include "steps.h"
#include "thaw.h"

int port_snow = 1;
#define WEATHER 0x8007AD00u         /* 0 clear, 1 rain, 2 snow, 3 storm, 4 blizzard */
#define SEASON 0x80070CF2u          /* 0 spring .. 3 winter; the day is right before it */
#define HERO 0x80071A00u            /* the player: 108 what he does, 256 where he stands */
#define NOTRACK 0x100u              /* the game leaves no tracks of him now: he rides, or it is another place */
#define STEP 32.0f                  /* a spot of ground */
#define FINE 6.0f                   /* a dot of the tracks' picture */
#define NET 8.0f                   /* between two knots of the net */
#define STRIDE 287.0f               /* from one foot to the other */
#define N 512

static GLuint prog, tprog, cprog, fprog, vprog, vao, t_area, t_rim, t_grain, t_track, track_fbo, hprog, t_heap, heap_fbo; int snow_heaps; static u32 day; static int anew; void snow_anew(void) { anew = 1; }
static int ground_made; static float *ground, *deep;        /* the ground, and how high the snow lies on it (0: there is none) */
static struct { float x, z, r, high, seed; } lump[2048]; static int nlump, HW, HH; static float melted = 1;
static int W, H, TW, TH; static float lox, loz, lowest, highest;
static float *grain;

/* ------------------------------------------------------------ waves */
float snow_noise(float x, float z) {
    float u = x / 1500.0f * N, v = z / 1500.0f * N, a, b; int i = (int)floorf(u), j = (int)floorf(v);
    if (!grain) return 0;
    u -= i; v -= j;
#define G(x, z) grain[((z) & (N - 1)) * N + ((x) & (N - 1))]
    a = G(i, j) + (G(i + 1, j) - G(i, j)) * u; b = G(i, j + 1) + (G(i + 1, j + 1) - G(i, j + 1)) * u;
    return a + (b - a) * v;
}
static u32 dice(u32 a, u32 b) { u32 h = a * 0x9E3779B1u ^ (b + 0x51ED270Bu) * 0x85EBCA6Bu; h ^= h >> 15; h *= 0xC2B2AE35u; h ^= h >> 13; h *= 0x27D4EB2Fu; return h ^ h >> 16; }
static void make_grain(void) {      /* waves of all sizes, without a seam */
    int o, i, j; float amp = 1, sum = 0;
    grain = (float *)calloc(N * N, sizeof *grain);
    for (o = 4; o <= 128; o *= 2, amp *= 0.52f) {
        sum += amp;
        for (j = 0; j < N; j++) for (i = 0; i < N; i++) {
            float u = (float)i * o / N, v = (float)j * o / N, a, b; int x = (int)u, y = (int)v; u -= x; v -= y; u = u * u * u * (u * (u * 6 - 15) + 10); v = v * v * v * (v * (v * 6 - 15) + 10);
#define D(p, q) ((dice((u32)((p) % o) + (u32)o * 131u, (u32)((q) % o)) & 0xFFFF) / 32767.5f - 1)
            a = D(x, y) + (D(x + 1, y) - D(x, y)) * u; b = D(x, y + 1) + (D(x + 1, y + 1) - D(x, y + 1)) * u;
            grain[j * N + i] += amp * (a + (b - a) * v);
        }
    }
    for (i = 0; i < N * N; i++) grain[i] /= sum;
}

/* ------------------------------------------------------------ the ground's shader */
#define GROUND_GLSL \
"layout(binding=5) uniform sampler2D u_area; layout(binding=6) uniform sampler2D u_track; layout(binding=12) uniform sampler2D u_heap; uniform vec4 u_map, u_tmap;\n"    /* corner x, z, 1 / size */ \
"float waves(vec2 p) { return 26.0 * texture(u_grain, p / 3300.0).r + 9.0 * texture(u_grain, p.yx / 1150.0 + 0.3).r; }\n" \
"float small(vec2 p) { vec2 q = vec2(dot(p, vec2(0.902, 0.431)), dot(p, vec2(-0.431, 0.902))); return 4.0 * texture(u_grain, q / vec2(420.0, 1100.0) + 0.1).r + 1.1 * texture(u_grain, p / 190.0).r; }\n" \
/* how high the snow lies: y of the ground, height, how far a track goes down (0..1) */ \
"layout(binding=11) uniform sampler2D u_rim; uniform float u_hills;\n"   /* mountain: at the edge of a cliff the ground up there, going on a little, its snow, and what lies on that side */ \
"uniform float u_lift; float lies = 99.0;\n"        /* how much snow there is, before the net is lifted off the ground */ \
"vec3 snow_at(vec2 p, bool fine) {\n" \
"  vec3 w = textureLod(u_area, (p - u_map.xy) * u_map.zw, 0.0).rgb; vec2 g = w.rg; float lip = 1.0; if (u_hills > 1.5) { vec3 r = textureLod(u_rim, (p - u_map.xy) * u_map.zw, 0.0).rgb; if (r.z > 0.5 || (w.z > 0.5 && r.z > 0.2)) g = r.xy; if (w.z > 0.5) { lip = clamp((r.z - 0.5) / 0.4, 0.0, 1.0); lip = sqrt(lip * (2.0 - lip)); } }\n" \
"  vec2 t = textureLod(u_track, (p - u_tmap.xy) * u_tmap.zw, 0.0).rg;\n" \
"  float d = g.y + (waves(p) + (fine ? small(p) : 0.0)) * smoothstep(2.0, 18.0, g.y); d = max(d, min(0.35 * g.y, 5.0)); if (u_thaw.z > 0.5) { float k = thaw_keep(p); d *= k * mix(0.70 + 0.30 * k, 1.0, u_thaw.y); } float heap = textureLod(u_heap, (p - u_tmap.xy) * u_tmap.zw, 0.0).r; heap = 62.0 * (1.0 - exp(-heap / 62.0)); d += heap + (fine ? 0.22 * min(heap, 16.0) * texture(u_grain, p / 95.0 + 0.4).r : 0.0); d = d * (1.0 - 0.90 * t.r) + 7.0 * t.g * (1.0 - t.r) * smoothstep(2.0, 14.0, g.y); if (u_thaw.z > 0.5) { lies = d; d = max(d, u_lift > 50.0 ? 14.0 : 3.0); }\n" \
"  if (lip < 1.0) { d = max(d * lip, 1.5); g.x += 20.0 * (1.0 - lip) * (1.0 - lip); lies = max(lies, 9.0 * (1.0 - lip)); }\n" \
"  return vec3(g.x, d * step(0.5, g.y), t.r);\n" \
"}\n"
static const char *VS =
"#version 450 core\n" SNOW_GLSL THAW_GLSL GROUND_GLSL
"uniform vec4 u_net[2]; out vec3 f_w; out float f_deep; flat out float f_edge;\n"          /* first knot x, z, one step right x, z; one step back x, z */
"float ground(vec2 p) { vec2 q = (p - u_map.xy) * u_map.zw; vec4 r = textureLod(u_rim, q, 0.0); return r.b > 0.5 ? r.r : textureLod(u_area, q, 0.0).r; }\n"
"void main() {\n"
"  vec2 k = vec2(float(gl_VertexID >> 1), float(gl_InstanceID + (gl_VertexID & 1))), p = u_net[0].xy + u_net[0].zw * k.x + u_net[1].xy * k.y;\n"
"  vec3 s = snow_at(p, false); f_w = vec3(p.x, s.x - s.y, p.y); f_edge = 1e6; f_deep = s.y; vec3 v = u_r * f_w + u_t;\n"
"  if (u_hills > 1.5) { float jump = 0.0, top = s.x; for (int i = 0; i < 8; i++) { float a = float(i) * 0.7854; vec2 e = vec2(cos(a), sin(a)); float h = ground(p + e * 11.0); jump = max(jump, abs(h - s.x)); top = min(top, min(h, ground(p + e * 34.0))); } if (jump > max(48.0, 17.0 * textureLod(u_rim, (p - u_map.xy) * u_map.zw, 0.0).a)) f_edge = top; }\n"        /* part of the sheet between an upper ground and a lower one: how high the upper lies */
"  gl_Position = vec4((u_p.xy * v.z + v.xy * u_p.z) / vec2(512.0, 256.0) - v.z, 4.0 + (u_thaw.z > 0.5 ? 4.0 * u_lift * (1.0 - smoothstep(3.0, 28.0, s.y)) / v.z : 0.0), v.z);\n"
"}\n";
static const char *FS =
"#version 450 core\n" SNOW_GLSL THAW_GLSL GROUND_GLSL
"in vec3 f_w; in float f_deep; flat in float f_edge; out vec4 o;\n"
"void main() {\n"
"  if (f_deep < 0.7) discard;\n"
"  bool lip = false; if (u_hills > 1.5) { lip = textureLod(u_area, (f_w.xz - u_map.xy) * u_map.zw, 0.0).b > 0.5; if (lip) { if (textureLod(u_rim, (f_w.xz - u_map.xy) * u_map.zw, 0.0).b < 0.5) discard; vec3 q = snow_at(f_w.xz, false); if (f_w.y > q.x - q.y + 22.0) discard; vec2 h1 = (f_w.xz - u_map.xy) * u_map.zw, h2 = 12.0 * u_map.zw; vec4 r = vec4(textureLod(u_rim, h1 + vec2(h2.x, 0.0), 0.0).r, textureLod(u_rim, h1 - vec2(h2.x, 0.0), 0.0).r, textureLod(u_rim, h1 + vec2(0.0, h2.y), 0.0).r, textureLod(u_rim, h1 - vec2(0.0, h2.y), 0.0).r); if (max(abs(r.x - r.y), abs(r.z - r.w)) > 40.0 + 30.0 * min(textureLod(u_rim, h1, 0.0).a, 8.0)) discard; } }\n"      /* the end of the snow, a smooth line */
"  vec2 g1 = (f_w.xz - u_map.xy) * u_map.zw, g2 = 32.0 * u_map.zw; vec4 by = vec4(textureLod(u_area, g1 + vec2(g2.x, 0.0), 0.0).r, textureLod(u_area, g1 - vec2(g2.x, 0.0), 0.0).r, textureLod(u_area, g1 + vec2(0.0, g2.y), 0.0).r, textureLod(u_area, g1 - vec2(0.0, g2.y), 0.0).r);\n"
"  float top = min(min(by.x, by.y), min(by.z, by.w)); bool drop = max(max(by.x, by.y), max(by.z, by.w)) - top > 45.0;\n"
"  if (u_hills > 1.5) { if (textureLod(u_rim, g1, 0.0).a > 9.0) drop = false; else if (!lip && f_w.y > f_edge + 6.0) discard; }\n"
"  if (u_hills > 1.5 && textureLod(u_rim, g1, 0.0).b < 0.5) { float least = min(min(textureLod(u_area, g1 + vec2(g2.x, 0.0), 0.0).g, textureLod(u_area, g1 - vec2(g2.x, 0.0), 0.0).g), min(textureLod(u_area, g1 + vec2(0.0, g2.y), 0.0).g, textureLod(u_area, g1 - vec2(0.0, g2.y), 0.0).g)); if (least < 1.0 && max(max(by.x, by.y), max(by.z, by.w)) - textureLod(u_area, g1, 0.0).r > 30.0) discard; }\n"      /* it does not creep up a rock */
"  if (drop && u_hills > 0.5) { vec2 g3 = 3.0 * g2, d1 = abs(by.xz - by.yw), d2 = abs(vec2(textureLod(u_area, g1 + vec2(g3.x, 0.0), 0.0).r - textureLod(u_area, g1 - vec2(g3.x, 0.0), 0.0).r, textureLod(u_area, g1 + vec2(0.0, g3.y), 0.0).r - textureLod(u_area, g1 - vec2(0.0, g3.y), 0.0).r)); drop = (d1.x > 45.0 && d2.x < 1.5 * d1.x) || (d1.y > 45.0 && d2.y < 1.5 * d1.y) || length(d1) > (u_hills > 1.5 ? max(88.0, 20.0 + 86.0 * textureLod(u_rim, g1, 0.0).a) : 88.0); }\n"       /* a hill goes on, a bridge does not */
"  bool nothing = u_hills > 1.5 && max(max(by.x, by.y), max(by.z, by.w)) > 2500.0;\n"        /* no ground next to it: nothing hangs down there */
"  if (textureLod(u_rim, g1, 0.0).b > 0.02 && u_hills > 1.5) { vec2 r = textureLod(u_rim, g1, 0.0).rg; vec3 q = snow_at(f_w.xz, false); if (f_w.y > r.x + 4.0 && abs(f_w.y - q.x + q.y) > 14.0) discard; }\n"
"  else if ((drop || nothing) && (f_w.y > top + 4.0 || (u_thaw.z > 0.5 && u_lift > 50.0 && f_deep < 20.0))) discard;\n"       /* beside a bridge it ends, it does not hang down to the water */
"  const float e = 3.5; vec3 s = snow_at(f_w.xz, true); float a = snow_at(f_w.xz + vec2(e, 0.0), true).y, b = snow_at(f_w.xz - vec2(e, 0.0), true).y, c = snow_at(f_w.xz + vec2(0.0, e), true).y, d = snow_at(f_w.xz - vec2(0.0, e), true).y;\n"
"  vec3 n = normalize(vec3(-(a - b) / (2.0 * e), -1.0, -(c - d) / (2.0 * e)));\n"
"  float low = 0.0; for (int i = 0; i < 6; i++) { float t = float(i) * 1.0472; low += textureLod(u_track, (f_w.xz + vec2(cos(t), sin(t)) * 20.0 - u_tmap.xy) * u_tmap.zw, 0.0).r / 6.0; }\n"       /* walls of a track around it take the sky away */
"  float open = 1.0 - 0.34 * s.z - 0.10 * max(s.z - low, 0.0); open *= 1.0 + 0.05 * clamp((waves(f_w.xz) - 1.0) / 9.0, -1.0, 1.0);\n"
"  float noise = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) * 6.2832;\n"
"  vec3 look = min(snow_look(f_w, n, s.z, open, noise), vec3(1.0));\n"
"  if (u_thaw.z > 0.5) { snow_at(f_w.xz, true); vec2 turned = vec2(dot(f_w.xz, vec2(0.80, 0.60)), dot(f_w.xz, vec2(-0.60, 0.80))); float cover = smoothstep(0.6, 4.6, lies + 1.5 * texture(u_grain, turned / 830.0).r + 1.1 * texture(u_grain, turned.yx / 310.0 + 0.4).r + 0.4 * texture(u_grain, f_w.xz / 97.0).r); if (cover < 1.0 && u_hills > 0.5 && textureLod(u_area, (f_w.xz - u_map.xy) * u_map.zw, 0.0).g < 9.0 && thaw_keep(f_w.xz) > 0.5) { if (cover < 0.5) discard; cover = 1.0; } if (cover < 1.0) {\n"        /* where it only ends against rock no earth shows; else the ground comes out; wet and dark at the edge of the snow */
"    vec3 e = u_r * f_w + u_t; float dark = 0.0; if (u_sunk.x > 0.5) dark = max(sun_shadow(f_w - vec3(0.0, 6.0, 0.0), vec3(0.0, -1.0, 0.0), noise, 16), sun_cards(f_w - vec3(0.0, 5.0, 0.0), noise, 14)); else { vec2 q = u_p.xy + e.xy * u_p.z / e.z; dark = 0.85 * tree_shadow(f_w); for (int i = 0; i < u_ovals; i++) dark = max(dark, 0.95 * (1.0 - smoothstep(0.45, 1.0, length((q - u_oval[i].xy) / u_oval[i].zw)))); }\n"
"    vec3 soil = thaw_ground(f_w.xz) * (u_sunk.x > 0.5 ? mix(u_lit, u_dark, dark) : mix(vec3(1.0), vec3(0.58, 0.61, 0.70), dark)); soil *= 1.0 - 0.30 * smoothstep(-0.8, 0.6, lies + 1.2 * texture(u_grain, f_w.zx / 170.0).r - 0.6);\n"
"    look = mix(soil, look, cover); } }\n"
"  o = vec4(look, 0.0);\n"
"}\n";

/* a footprint, stamped into the tracks: red how deep, green what was pushed up beside it */
static int track_new;               /* nothing is in the picture of the tracks yet */
static const char *TVS =
"#version 450 core\n"
"uniform vec4 u_tmap, u_print; uniform vec2 u_way; out vec2 f_p;\n"        /* place x, z, half length, half width; the way it points */
"void main() { vec2 c = vec2(gl_VertexID == 1 || gl_VertexID == 3 || gl_VertexID == 4 ? 1.0 : -1.0, gl_VertexID == 2 || gl_VertexID == 4 || gl_VertexID == 5 ? 1.0 : -1.0) * (u_print.zw + 26.0);\n"
"  f_p = c; vec2 w = u_print.xy + u_way * c.x + vec2(-u_way.y, u_way.x) * c.y; gl_Position = vec4((w - u_tmap.xy) * u_tmap.zw * 2.0 - 1.0, 0.5, 1.0); }\n";
static const char *TFS =
"#version 450 core\n"
"in vec2 f_p; uniform vec4 u_print; uniform int u_kind; uniform float u_seed, u_deep; out vec4 o;\n"
"float egg(vec2 p, vec2 c, vec2 r) { vec2 q = (p - c) / r; return (length(q) - 1.0) * min(r.x, r.y); }\n"         /* about the distance to its edge */
"float line(vec2 p, vec2 a, vec2 b) { vec2 w = b - a; return length(p - a - w * clamp(dot(p - a, w) / dot(w, w), 0.0, 1.0)); }\n"
"void main() {\n"
"  vec2 p = f_p, r = u_print.zw; float d;\n"
"  if (u_kind >= 4) {\n"       /* the animals: small and sharp */
"    p += 0.7 * sin(p.yx * 0.31 + u_seed); float in_ = 0.0;\n"
"    if (u_kind == 4) { float t = max(r.x * 0.15, 2.5), h = -0.22 * r.x; d = min(min(line(p, vec2(h, 0.0), vec2(r.x, 0.0)), line(p, vec2(h, 0.0), vec2(r.x * 0.62, r.y))), min(line(p, vec2(h, 0.0), vec2(r.x * 0.62, -r.y)), line(p, vec2(h, 0.0), vec2(-r.x, 0.0)) + 0.25 * t)) - t; }\n"       /* a bird: three toes and one behind */
"    else if (u_kind == 5) { d = egg(p, vec2(-r.x * 0.44, 0.0), vec2(r.x * 0.42, r.y * 0.60)); for (int i = 0; i < 2; i++) { float s = i == 0 ? 1.0 : -1.0; d = min(d, min(egg(p, vec2(r.x * 0.74, s * r.y * 0.33), vec2(r.x * 0.24, r.y * 0.17)), egg(p, vec2(r.x * 0.30, s * r.y * 0.88), vec2(r.x * 0.23, r.y * 0.17)))); } }\n"       /* a paw: the pad and four toes */
"    else if (u_kind == 6) { float in2 = 0.10 * r.y * (p.x / r.x), y = abs(p.y); d = egg(vec2(p.x, y), vec2(0.0, r.y * 0.50 - in2), vec2(r.x, r.y * 0.40)); }\n"       /* split in two */
"    else if (u_kind == 7) { d = egg(p, vec2(0.0), r); in_ = 1.0 - smoothstep(-3.0, 3.0, min(egg(p, vec2(-r.x * 0.18, 0.0), r * vec2(0.62, 0.56)), egg(p, vec2(-r.x * 0.75, 0.0), r * vec2(0.45, 0.40)))); }\n"      /* a horse: the rim is deeper than the middle, open behind */
"    else d = egg(p, vec2(0.0), vec2(r.x, r.y * (0.85 + 0.25 * p.x / r.x)));\n"
"    o = vec4((1.0 - smoothstep(-3.5, 3.0, d)) * (1.0 - 0.5 * in_), smoothstep(0.0, 4.0, d) * (1.0 - smoothstep(4.0, 13.0, d)) * 0.75, 0.0, 0.0) * u_deep; return;\n"
"  }\n"
"  p += 1.6 * sin(p.yx * 0.31 + u_seed);\n"
"  if (u_kind == 0) { d = min(egg(p, vec2(r.x * 0.30, 0.0), vec2(r.x * 0.70, r.y)), egg(p, vec2(-r.x * 0.62, 0.0), vec2(r.x * 0.38, r.y * 0.80))); d = min(d, egg(p, vec2(-r.x * 0.2, 0.0), vec2(r.x * 0.5, r.y * 0.62))); }\n"     /* a boot */
"  else if (u_kind == 1) { d = egg(p, vec2(-r.x * 0.25, 0.0), vec2(r.x * 0.55, r.y * 0.62)); for (int i = 0; i < 4; i++) { float a = (float(i) - 1.5) * 0.52; d = min(d, egg(p, vec2(cos(a), sin(a)) * vec2(r.x * 0.72, r.y * 0.95), vec2(r.x * 0.24, r.y * 0.22))); } }\n"        /* a paw */
"  else if (u_kind == 3) { float a = 1.0 - smoothstep(0.6, 1.0, length(f_p) / r.x); o = vec4(a, a, 0.0, 0.0); return; }\n"         /* filled up */
"  else { d = min(egg(p, vec2(0.0, r.y * 0.45), vec2(r.x, r.y * 0.44)), egg(p, vec2(0.0, -r.y * 0.45), vec2(r.x, r.y * 0.44))); }\n"      /* a hoof */
"  float bar = u_kind == 0 ? 0.045 * smoothstep(0.2, 0.9, sin(p.x * 0.42)) : 0.0;\n"       /* the sole's profile */
"  float down = (1.0 - smoothstep(-11.0, 4.5, d)) * (1.0 - bar), rim = smoothstep(0.0, 7.0, d) * (1.0 - smoothstep(6.0, 21.0, d)) * (0.65 + 0.35 * sin(atan(f_p.y, f_p.x) * 3.0 + u_seed));\n"
"  o = vec4(down, rim, 0.0, 0.0);\n"
"}\n";
/* a lump of snow that has come down: its height is added; broken pieces rather than a smooth hill */
static const char *HFS =
"#version 450 core\n"
"in vec2 f_p; uniform vec4 u_print; uniform float u_seed, u_high; out vec4 o;\n"
"void main() { float t = atan(f_p.y, f_p.x), d = length(f_p) / u_print.z * (1.0 + 0.16 * sin(t * 3.0 + u_seed) + 0.10 * sin(t * 5.0 + u_seed * 2.3)); vec2 q = f_p / u_print.z; float top = 1.0 + 0.22 * sin(q.x * 7.0 + u_seed) * sin(q.y * 8.0 + u_seed * 1.7); o = vec4(u_high * top * (1.0 - smoothstep(0.35, 1.0, d)), 0.0, 0.0, 0.0); }\n";
static const char *CVS = "#version 450 core\nvoid main() { gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.5, 1.0); }\n";
static const char *CFS = "#version 450 core\nuniform vec4 u_much; out vec4 o; void main() { o = u_much; }\n";

/* ------------------------------------------------------------ the snow that falls */
#define AIR_GLSL \
"uint h(uint x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ x >> 16; }\n" \
"vec4 rnd(uint x) { x = h(x); uint y = h(x + 0x9E3779B9u); return vec4(x & 0xFFFFu, x >> 16, y & 0xFFFFu, y >> 16) / 65535.0; }\n"
static const char *AVS =
"#version 450 core\n" AIR_GLSL
"uniform mat3 u_r; uniform vec3 u_t, u_p, u_box; uniform vec4 u_air, u_map; uniform float u_dot; layout(binding=5) uniform sampler2D u_area; out vec2 f_c; flat out vec3 f_k;\n"      /* u_air: wind x, z, seconds, blizzard */
"vec3 see(vec3 w) { vec3 v = u_r * w + u_t; return vec3(u_p.xy + v.xy * u_p.z / v.z, v.z); }\n"
"void main() {\n"
"  const vec2 corner[6] = vec2[6](vec2(-1,-1), vec2(1,-1), vec2(-1,1), vec2(1,-1), vec2(1,1), vec2(-1,1));\n"
"  uint id = uint(gl_InstanceID); vec4 a = rnd(id * 3u + 5u); float big = pow(a.z, 3.0), wild = u_air.w;\n"
"  float speed = mix(330.0, 560.0, a.x) * (1.0 + 0.35 * big) * mix(1.0, 2.3, wild), fall = 1900.0 / speed, T = fall + 0.9, tt = u_air.z / T + a.y * 91.0, turn = floor(tt), at = (tt - turn) * T;\n"
"  vec4 b = rnd(id * 7919u + uint(turn) * 104729u); vec2 g = u_box.xy + (fract(b.xy - u_box.xy / u_box.z) - 0.5) * u_box.z, uv = (g - u_map.xy) * u_map.zw;\n"
"  vec2 q = textureLod(u_area, uv, 0.0).rg; bool on = all(greaterThan(uv, vec2(0.0))) && all(lessThan(uv, vec2(1.0))); float y = on ? q.x - q.y : 0.0, left = max(fall - at, 0.0), ph = a.w * 6.283;\n"
/* it swings, and the wind carries it; that dies down as it settles */
"  float loose = min(left * 2.5, 1.0), sway = mix(46.0, 95.0, b.z) * loose;\n"
"  vec3 w = vec3(g.x, y - 2.0, g.y) - vec3(u_air.x, 0.0, u_air.y) * left; w.y -= left * speed; w.xz += sway * vec2(sin(at * (1.1 + b.w) + ph), cos(at * (0.9 + b.z) + ph * 1.7));\n"
"  vec3 p = see(w); gl_Position = vec4(0.0, 0.0, -1.0, 1.0); f_c = vec2(0.0); f_k = vec3(0.0); if (p.z < 1200.0 || (at >= fall && !on)) return;\n"
"  vec3 p2 = see(w - (vec3(u_air.x, speed, u_air.y)) * 0.030 * wild * loose); vec2 along = p.xy - p2.xy; float len = length(along);\n"
"  float r = mix(0.90, 2.10, a.x * 0.35 + 0.65 * big) * 9000.0 / p.z, show = max(r, 0.60 * u_dot); vec2 c = corner[gl_VertexID], x = len > 0.01 ? along / len : vec2(1.0, 0.0), n = vec2(-x.y, x.x);\n"
"  vec2 s = p.xy + (c.x * (show + len * 0.5) * x + c.y * show * n); f_c = c;\n"
"  f_k = vec3(min(1.0, r * r / (show * show)) * mix(0.95, 0.72, big) / (1.0 + 0.35 * len / show) * (at > fall ? 1.0 - (at - fall) / 0.9 : min(at * 2.0, 1.0)), ph + at * (b.x - 0.5) * 2.0, wild > 0.5 || r < 3.2 * u_dot || big < 0.45 ? 0.0 : big);\n"
"  gl_Position = vec4((s / vec2(512.0, 256.0) - 1.0) * p.z, 4.0, p.z);\n"
"}\n";
static const char *AFS =
"#version 450 core\n"
"in vec2 f_c; flat in vec3 f_k; out vec4 o;\n"
"void main() {\n"
"  float d = length(f_c), a = 1.0 - smoothstep(0.15, 1.0, d);\n"
"  if (f_k.z > 0.0) { float t = atan(f_c.y, f_c.x) + f_k.y, arm = abs(cos(t * 3.0)); a = max(a * 0.75, (1.0 - smoothstep(0.75, 1.0, d)) * smoothstep(0.80, 0.98, arm + 0.25 * (1.0 - d))); }\n"        /* the big ones have six arms */
"  a *= f_k.x; if (a < 0.006) discard; o = vec4(vec3(0.97, 0.98, 1.0), a);\n"
"}\n";
/* a blizzard also hides what is far away, and blows snow along the ground */
static const char *VFS =
"#version 450 core\n"
"layout(binding=1) uniform sampler2D u_depth; layout(binding=10) uniform sampler2D u_grain; uniform mat3 u_r; uniform vec3 u_t, u_p, u_org; uniform vec4 u_air; uniform vec2 u_run; out vec4 o;\n"
"void main() {\n"
"  ivec2 px = ivec2(gl_FragCoord.xy) + ivec2(u_org.xy); float d = texelFetch(u_depth, px, 0).r, z = d > 0.0 ? 4.0 / d : 14000.0;\n"
"  vec2 s = (vec2(px) + 0.5) / u_org.z - u_p.xy; vec3 w = inverse(u_r) * (vec3(s * z / u_p.z, z) - u_t); vec2 dir = normalize(u_air.xy), q = vec2(dot(w.xz, dir), dot(w.xz, vec2(-dir.y, dir.x)));\n"
"  float high = clamp(-w.y / 900.0, 0.0, 1.0), a = texture(u_grain, q / vec2(5200.0, 1500.0) - vec2(u_run.x, 0.0)).r, b = texture(u_grain, q / vec2(2300.0, 520.0) - vec2(u_run.y, 0.4)).r;\n"
"  float mist = 0.22 + 0.30 * a, low = smoothstep(0.02, 0.42, b + 0.5 * a) * (1.0 - smoothstep(0.0, 0.25, high));\n"
"  o = vec4(0.90, 0.93, 0.98, clamp(mist * u_air.w + 0.34 * low * u_air.w, 0.0, 0.7));\n"
"}\n";

/* ------------------------------------------------------------ getting ready */
static GLuint picture(GLenum store, GLenum fmt, int w, int h, const void *p, int levels, GLenum wrap) {
    GLuint t;
    gl.GenTextures(1, &t); gl.BindTexture(GL_TEXTURE_2D, t); gl.TexStorage2D(GL_TEXTURE_2D, levels, store, w, h); gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
    if (p) gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, fmt, GL_FLOAT, p);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, levels > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
    if (levels > 1) gl.GenerateMipmap(GL_TEXTURE_2D);
    return t;
}
static int init(void) {
    static int done;
    if (done) return done > 0;
    done = -1;
    prog = glr_program(VS, FS, "snow"); tprog = glr_program(TVS, TFS, "footprint"); cprog = glr_program(CVS, CFS, "fresh snow"); fprog = glr_program(AVS, AFS, "snowfall"); vprog = glr_program(CVS, VFS, "blizzard"); hprog = glr_program(TVS, HFS, "heap of snow");
    if (!prog || !tprog || !cprog || !fprog || !vprog || !hprog) return 0;
    if (!grain) make_grain();
    t_grain = picture(GL_R16F, GL_RED, N, N, grain, 9, GL_REPEAT);
    gl.GenVertexArrays(1, &vao); gl.GenFramebuffers(1, &track_fbo); gl.GenFramebuffers(1, &heap_fbo);
    done = 1;
    return 1;
}
static void switched(void) {        /* tests: HMBTN_SNOWFLIP=3000,3200 turns it off or on at these blanks, like the menu */
    static int at[2] = { -1, -1 }, i = -1; if (i < 0) { const char *e = getenv("HMBTN_SNOWFLIP"); i = e && sscanf(e, "%d,%d", &at[0], &at[1]) == 2 ? 0 : 2; }
    if (i < 2 && vblank_count >= (u32)at[i]) { port_snow = !port_snow; i++; }
}
int snow_ready(void) { switched(); return gpu_gl && port_snow && outdoors() && (RD16(SEASON) & 3) == 3 && (RD32(AREA_MAP) < 222 || RD32(AREA_MAP) == 227) && init(); }        /* the other festivals have no snow */
int snow_falls(void) { int w = RD16(WEATHER); return (w == 2 || w == 4) && snow_ready() ? w / 2 : 0; }

/* ------------------------------------------------------------ what lies under it */
typedef struct { float p[3][3]; int v[3]; int bare, rim, own, tp, cl, bank; float uv[3][2]; } face_t;       /* bare: a steep rock, snow does not stay on it; rim: the old picture of a snowy edge, ours reaches as far */
static hides_t rims;         /* old pictures of a ragged snowy edge: ours has its own */
void snow_object(u32 ob, int back) { hides_object(&rims, ob, back, snow_ready()); }
static int root(int *up, int i) { while (up[i] != i) i = up[i] = up[up[i]]; return i; }

/* Where the ground ends at a cliff: a second layer holds the upper ground going on a little, and a soft mask says how far; so the edge is a smooth line, not the squares of the map. */
static float *open_;        /* 1: beyond that edge there is no other snow */
static u8 *steep;          /* a steep bank that is painted white: a hill, no cliff */
static void cliffs(const float *g, const float *deep_, const u8 *there, const u8 *bare, const float *lean, float *map) {
    static const int DX[4] = { 1, -1, 0, 0 }, DZ[4] = { 0, 0, 1, -1 }; int n = W * H, i, j, k, a, b, pass, found = 0; float *t = malloc(sizeof(float) * 4 * n), *m = calloc(n, sizeof *m), *o = calloc(n, sizeof *o), *lo = malloc(sizeof(float) * 2 * n); u8 *rim = calloc(n, 1), *near_ = calloc(n, 1), *keep = calloc(n, 1); open_ = calloc(n, sizeof *open_);
    for (i = 0; i < n; i++) { t[i * 4] = g[i]; t[i * 4 + 1] = deep_[i]; t[i * 4 + 3] = lean[i]; if (!there[i] && g[i] == 0) t[i * 4] = map[i * 2] = 3000; }
    if (RD16(AREA_PLACE) != 12 && RD16(AREA_PLACE) != 15) for (j = 2; j < H - 2; j++) for (i = 2; i < W - 2; i++) {
        int c = j * W + i; if (!there[c] || deep_[c] < 1) continue;
        for (k = 0; k < 4; k++) {
            int d = DZ[k] * W + DX[k], q = c + d; float jump = there[q] ? g[q] - g[c] : 1e9f, up = there[c - d] ? fabsf(g[c] - g[c - d]) : 0, down = there[q] && there[q + d] ? fabsf(g[q + d] - g[q]) : 0;
            if (there[q] && !bare[q] && deep_[q] >= 1) { int near_bank = 0; for (b = -2; b <= 2; b++) for (a = -2; a <= 2; a++) { int x = i + DX[k] + a, z = j + DZ[k] + b; near_bank |= steep[c + b * W + a]; if (x >= 0 && z >= 0 && x < W && z < H) near_bank |= steep[z * W + x]; } if (near_bank) continue; }
            if (jump > 100 || (jump > 45 && jump > 1.8f * fmaxf(up, down)) || (there[q] && bare[q] && jump > 0)) { rim[c] = 1; found++; if (jump > 1e8f || bare[q] || deep_[q] < 1) { lo[c * 2] = g[c]; lo[c * 2 + 1] = 0; rim[c] = 2; } else { lo[c * 2] = g[q]; lo[c * 2 + 1] = deep_[q]; } break; }
        }
    }
    for (j = 4; j < H - 4; j++) for (i = 4; i < W - 4; i++) if (rim[j * W + i]) for (b = -4; b <= 4; b++) for (a = -4; a <= 4; a++) {
        int c = j * W + i, q = c + b * W + a, r = abs(a) > abs(b) ? abs(a) : abs(b);
        if (there[q] && deep_[q] >= 1 && fabsf(g[q] - g[c]) < 20 + 42 * r * fmaxf(lean[c], lean[q])) m[q] = 1;
        else if (r <= 2 && 10 - a * a - b * b > near_[q] && !(there[q] && g[q] < g[c] - 45)) { near_[q] = (u8)(10 - a * a - b * b); t[q * 4] = g[c]; t[q * 4 + 1] = deep_[c]; }
    }
    for (j = 4; j < H - 4; j++) for (i = 4; i < W - 4; i++) if (rim[j * W + i] == 2) {        /* there it ends in a lip that goes on a little */
        int c = j * W + i; for (b = -3; b <= 3; b++) for (a = -3; a <= 3; a++) { open_[c + b * W + a] = 1; if (abs(a) < 3 && abs(b) < 3 && (!there[c + b * W + a] || g[c + b * W + a] > g[c] + 12)) keep[c + b * W + a] = 1; }
        for (k = 0; k < 4; k++) { int q = c + DZ[k] * W + DX[k]; if (!there[q] || g[q] > g[c] + 12) m[q] = 1; }
    }
    memset(near_, 0, n);
    for (j = 2; j < H - 2; j++) for (i = 2; i < W - 2; i++) { int c = j * W + i; if (there[c] && deep_[c] >= 1) for (b = -2; b <= 2; b++) for (a = -2; a <= 2; a++) {        /* at the foot of a rock wall the snow goes on into it, level */
        int q = c + b * W + a; if (there[q] && bare[q] && g[q] < g[c] - 4 && 10 - a * a - b * b > near_[q]) { near_[q] = (u8)(10 - a * a - b * b); map[q * 2] = g[c]; map[q * 2 + 1] = deep_[c]; if (!keep[q]) { t[q * 4] = g[c]; t[q * 4 + 1] = deep_[c]; } }
    } }
    for (pass = 0; pass < 2; pass++) { for (j = 1; j < H - 1; j++) for (i = 1; i < W - 1; i++) { int c = j * W + i; o[c] = (4 * m[c] + 2 * (m[c - 1] + m[c + 1] + m[c - W] + m[c + W]) + m[c - W - 1] + m[c - W + 1] + m[c + W - 1] + m[c + W + 1]) / 16; } memcpy(m, o, sizeof(float) * n); }
    for (i = 0; i < n; i++) { t[i * 4 + 2] = m[i]; if (rim[i]) { map[i * 2] = lo[i * 2]; map[i * 2 + 1] = lo[i * 2 + 1]; } }
    for (j = 1; j < H - 1; j++) for (i = 1; i < W - 1; i++) if (steep[j * W + i]) for (b = -1; b <= 1; b++) for (a = -1; a <= 1; a++) { int q = (j + b) * W + i + a; if (there[q] && !bare[q] && deep_[q] >= 1) t[q * 4 + 3] = 14; }        /* there it hangs down as far as the bank goes */
    t_rim = picture(GL_RGBA32F, GL_RGBA, W, H, t, 1, GL_CLAMP_TO_EDGE);
    rt_log("snow: %d squares at the edge of a cliff\n", found); free(t); free(m); free(o); free(lo); free(rim); free(near_); free(keep);
}

/* what the game's own winter picture shows better: the ice on the mountain lake, the planks of the hanging bridge with their snow, the bare stones around the hot spring */
static int own_snow(int tp, int cl, float a, float b, float c) {
    tp &= 31;
    if (RD16(AREA_PLACE) == 12) return tp == 6 && cl == 0x3114;
    if (RD16(AREA_PLACE) != 13) return 0;
    if (tp == 5 && cl == 0x3314) return 1;
    return fabsf(a + 1536) < 24 && fabsf(b + 1536) < 24 && fabsf(c + 1536) < 24 && ((tp == 5 && cl >= 0x2C54 && cl <= 0x2D54 && (cl & 63) == 20) || (tp == 6 && cl == 0x3214));
}
static u32 area_tmd;         /* seen, but not covered yet: the snow was switched off */
/* All faces of the area that look up, sorted into pieces that hang together: the largest is the ground, the others are roofs, steps, signs. */
void snow_area(u32 tmd) {
    extern u16 texel_at(int tpage, int clut, int u, int v, u32 *at);
    static const u8 F[8][5] = { { 3, 0, 8, 16, 0 }, { 3, 4, 20, 28, 1 }, { 4, 0, 8, 16, 0 }, { 4, 4, 24, 32, 1 }, { 3, 0, 16, 24, 0 }, { 3, 4, 28, 36, 1 }, { 4, 0, 20, 28, 0 }, { 4, 4, 36, 44, 1 } };
    int nobj = (int)RD32(tmd + 8), o, i, j, k, t, nf = 0, cap = 0, nv = 0, *up, *hash, biggest = 0; u32 base = tmd + 12; face_t *f = 0; float (*at)[3], *size, hix = -1e9f, hiz = -1e9f; u8 *wall, *bare, *there, *wetland; float *gap, *lean;
    Uint64 t0 = SDL_GetPerformanceCounter();
    float x0 = 1e9f, z0 = 1e9f; struct { float x0, x1, z0, z1, h; } *walls = 0; float (*pale)[6] = 0; int npale = 0; int nwall = 0, wallcap = 0; u8 *soil;
    rims.n = 0; area_tmd = tmd; if (!snow_ready() || nobj <= 0 || nobj > 2000) return;
    area_tmd = 0;
    caps_clear();
    for (o = 0; o < nobj; o++) {
        u32 ob = base + o * 28, vt = base + RD32(ob), p = base + RD32(ob + 16); int np = (int)RD32(ob + 20), n = (int)RD32(ob + 4);
        for (i = 0; i < np && i < 20000; i++) {
            u32 mode = RD8(p + 3); const u8 *q = F[(mode >> 2 & 1) | (mode >> 3 & 1) << 1 | (mode >> 4 & 1) << 2]; float P[4][3]; int hole = 0, light = 0, green = 0, blue = 0, rim = 0, own = 0;
            if ((mode & 0xE0) != 0x20) break;
            for (k = 0; k < q[0]; k++) { int vi = RD16(p + q[2] + k * 2); u32 a = vt + (vi < n ? vi : 0) * 8; P[k][0] = (s16)RD16(a); P[k][1] = (s16)RD16(a + 2); P[k][2] = (s16)RD16(a + 4); }
            if (q[4]) {         /* leaves are pictures with holes */
                int tp = RD16(p + q[1] + 6), cl = RD16(p + q[1] + 2), u0 = 255, u1 = 0, v0 = 255, v1 = 0, a, b;
                for (k = 0; k < q[0]; k++) { int u = RD8(p + q[1] + k * 4), v = RD8(p + q[1] + k * 4 + 1); if (u < u0) u0 = u; if (u > u1) u1 = u; if (v < v0) v0 = v; if (v > v1) v1 = v; }
                for (b = 0; b < 8; b++) for (a = 0; a < 8; a++) { u16 c_ = texel_at(tp, cl, u0 + (u1 - u0) * (2 * a + 1) / 16, v0 + (v1 - v0) * (2 * b + 1) / 16, 0); hole += c_ == 0; light += (c_ & 31) + (c_ >> 5 & 31) + (c_ >> 10 & 31); green += c_ >> 5 & 31; blue += c_ >> 10 & 31; }
            }
            if (hole > 6 && hole <= 48 && !(mode & 2) && !(RD16(AREA_PLACE) == 13 && RD16(p + q[1] + 2) == 0x3314) && RD16(AREA_PLACE) >= 12 && RD16(AREA_PLACE) <= 14 && light > (64 - hole) * 3 * 22) { float lo = 1e9f, hi = -1e9f; for (k = 0; k < q[0]; k++) { lo = fminf(lo, P[k][1]); hi = fmaxf(hi, P[k][1]); } 
                { float ax = P[1][0] - P[0][0], ay = P[1][1] - P[0][1], az = P[1][2] - P[0][2], bx = P[2][0] - P[0][0], by = P[2][1] - P[0][1], bz = P[2][2] - P[0][2], n0 = ay * bz - az * by, n1 = az * bx - ax * bz, n2 = ax * by - ay * bx; rim = hi - lo < 130 || fabsf(n1) > 0.14f * sqrtf(n0 * n0 + n1 * n1 + n2 * n2); }       /* it lies on the ground, on a slope too; it does not hang down */
                if (rim) hides_add(&rims, ob, p, q[2], q[0]); }
            if (RD16(AREA_PLACE) == 15) { for (k = 0; k < q[0] && P[k][2] - P[k][0] > 15400; k++) {} if (k == q[0]) { p += q[3]; continue; } }        /* behind the summit: a painted backdrop */
            for (t = 0; t < q[0] - 2; t++) {
                float *A = P[t], *B = P[t + 1], *C = P[t + 2], ux = B[0] - A[0], uy = B[1] - A[1], uz = B[2] - A[2], vx = C[0] - A[0], vy = C[1] - A[1], vz = C[2] - A[2], nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx, l = sqrtf(nx * nx + ny * ny + nz * nz);
                int bank; if (l < 1) continue;
                bank = RD16(AREA_PLACE) >= 12 && RD16(AREA_PLACE) <= 14 && hole == 0 && q[4] && light > 64 * 3 * 20 && blue * 1.6f > green && fabsf(ny) < 0.35f * l && fabsf(ny) > 0.14f * l;
                if (!bank && RD16(AREA_PLACE) >= 12 && RD16(AREA_PLACE) <= 14 && hole == 0 && fabsf(ny) < 0.35f * l && q[4] && light > 64 * 3 * 20 && blue * 1.6f > green && fmaxf(A[1], fmaxf(B[1], C[1])) - fminf(A[1], fminf(B[1], C[1])) > 90) { pale = realloc(pale, sizeof *pale * (size_t)(npale + 3)); for (k = 0; k < 3; k++) { const float *a = P[t + k], *b = P[t + (k + 1) % 3]; pale[npale][0] = a[0]; pale[npale][1] = a[2]; pale[npale][2] = b[0]; pale[npale][3] = b[2]; pale[npale][4] = a[1]; pale[npale++][5] = b[1]; } }
                if (!bank && fabsf(ny) < (fmaxf(A[1], fmaxf(B[1], C[1])) < -300 && hole <= 6 ? 0.18f : 0.35f) * l) {        /* a wall or a fence: snow drifts up against it */
                    float low = fmaxf(A[1], fmaxf(B[1], C[1])), top = fminf(A[1], fminf(B[1], C[1]));
                    if ((on_mountain() ? low - top > 90 : low > -30 && low < 30 && top < -90)) for (k = 0; k < 3; k++) {
                        const float *a = P[t + k], *b = P[t + (k + 1) % 3]; if (on_mountain() ? a[1] < low - 30 || b[1] < low - 30 : a[1] < -30 || b[1] < -30) continue;
                        if (nwall == wallcap) { wallcap = wallcap ? wallcap * 2 : 512; walls = realloc(walls, sizeof *walls * wallcap); }
                        walls[nwall].x0 = a[0]; walls[nwall].x1 = b[0]; walls[nwall].z0 = a[2]; walls[nwall].z1 = b[2]; walls[nwall++].h = hole > 6 ? 0.45f : 1;
                    }
                    continue;
                }
                if (RD16(AREA_PLACE) == 44 && fminf(A[0], fminf(B[0], C[0])) > 1400 && fminf(A[2], fminf(B[2], C[2])) > 3950) continue;        /* the ship is all rails, ropes and small roofs; the game has painted its snow */
                if (q[4] && own_snow(RD16(p + q[1] + 6), RD16(p + q[1] + 2), A[1], B[1], C[1])) continue;
                own = RD16(AREA_PLACE) == 52; for (k = 0; k < 3 && own; k++) own = P[t + k][0] >= -5810 && P[t + k][0] <= -5190 && P[t + k][2] >= 3990 && P[t + k][2] <= 6170 && P[t + k][1] > -230; if (own && fminf(A[1], fminf(B[1], C[1])) > -30) own = 0;        /* the porch of the forest hut has a roof, and the game paints snow on its steps; it still counts as something below that roof */
                if ((hole > 6 && !rim) || tree_hides(p) || water_takes(p) || lumber_hides(p) || smoke_warm(p, A, B, C)) continue;
                if (nf == cap) { cap = cap ? cap * 2 : 8192; f = (face_t *)realloc(f, sizeof *f * cap); }
                memcpy(f[nf].p[0], A, 12); memcpy(f[nf].p[1], B, 12); memcpy(f[nf].p[2], C, 12); f[nf++].bare = on_mountain() && q[4] && fabsf(ny) < 0.68f * l && light < 64 * 3 * 21 && blue * 1.09f > green;        /* rock, not a tuft of grass */
                f[nf - 1].own = own; f[nf - 1].bank = bank; f[nf - 1].rim = rim; if (rim) { f[nf - 1].tp = RD16(p + q[1] + 6); f[nf - 1].cl = RD16(p + q[1] + 2); for (k = 0; k < 3; k++) { f[nf - 1].uv[k][0] = RD8(p + q[1] + (u32)(t + k) * 4); f[nf - 1].uv[k][1] = RD8(p + q[1] + (u32)(t + k) * 4 + 1); } }
            }
            p += q[3];
        }
    }
    if (!nf) { free(walls); free(pale); return; }
    /* corners at the same place are one corner */
    at = malloc(sizeof *at * nf * 3); up = malloc(sizeof(int) * nf * 3); size = calloc(nf * 3, sizeof *size); hash = malloc(sizeof(int) * 65536); memset(hash, -1, sizeof(int) * 65536);
    for (i = 0; i < nf; i++) for (k = 0; k < 3; k++) {
        const float *q = f[i].p[k]; u32 h = dice((u32)(int)(q[0] + 40000) * 31u + (u32)(int)(q[1] + 40000), (u32)(int)(q[2] + 40000)) & 65535;
        while (hash[h] >= 0 && memcmp(at[hash[h]], q, 12)) h = (h + 1) & 65535;
        if (hash[h] < 0) { if (nv >= 60000) { k = -1; break; } hash[h] = nv; memcpy(at[nv], q, 12); up[nv] = nv; nv++; }
        f[i].v[k] = hash[h];
    }
    for (i = 0; i < nf; i++) for (k = 1; k < 3; k++) up[root(up, f[i].v[k])] = root(up, f[i].v[0]);
    for (i = 0; i < nf; i++) { const float *a = f[i].p[0], *b = f[i].p[1], *c = f[i].p[2]; int r = root(up, f[i].v[0]); size[r] += fabsf((b[0] - a[0]) * (c[2] - a[2]) - (c[0] - a[0]) * (b[2] - a[2])); if (size[r] > size[biggest]) biggest = r; }
    /* the ground, as a picture from above */
    for (i = 0; i < nf; i++) if (root(up, f[i].v[0]) == biggest) for (k = 0; k < 3; k++) { x0 = fminf(x0, f[i].p[k][0]); hix = fmaxf(hix, f[i].p[k][0]); z0 = fminf(z0, f[i].p[k][2]); hiz = fmaxf(hiz, f[i].p[k][2]); }
    soil = calloc((size_t)nv + 1, 1); soil[biggest] = 1;
    if (!on_farm()) {        /* elsewhere the ground is in several pieces: every large one with none of the others under it */
        for (i = 0; i < nv; i++) if (up[i] == i && i != biggest && size[i] > 260000) {
            float all = 0, over = 0, foot = -1e9f;
            for (j = 0; j < nf; j++) if (root(up, f[j].v[0]) == i) {
                const float *a = f[j].p[0], *b = f[j].p[1], *c = f[j].p[2]; float ar = fabsf((b[0] - a[0]) * (c[2] - a[2]) - (c[0] - a[0]) * (b[2] - a[2])), x = (a[0] + b[0] + c[0]) / 3, y = (a[1] + b[1] + c[1]) / 3, z = (a[2] + b[2] + c[2]) / 3; all += ar; foot = fmaxf(foot, fmaxf(a[1], fmaxf(b[1], c[1])));
                for (k = 0; k < nf; k++) { const float *p = f[k].p[0], *q = f[k].p[1], *r = f[k].p[2]; float det, l1, l2; if (fminf(p[0], fminf(q[0], r[0])) > x || fmaxf(p[0], fmaxf(q[0], r[0])) < x || fminf(p[2], fminf(q[2], r[2])) > z || fmaxf(p[2], fmaxf(q[2], r[2])) < z) continue;
                    if (root(up, f[k].v[0]) == i || size[root(up, f[k].v[0])] < 260000) continue;
                    det = (q[0] - p[0]) * (r[2] - p[2]) - (r[0] - p[0]) * (q[2] - p[2]); l1 = ((x - p[0]) * (r[2] - p[2]) - (r[0] - p[0]) * (z - p[2])) / det; l2 = ((q[0] - p[0]) * (z - p[2]) - (x - p[0]) * (q[2] - p[2])) / det;
                    if (l1 >= 0 && l2 >= 0 && l1 + l2 <= 1 && p[1] + (q[1] - p[1]) * l1 + (r[1] - p[1]) * l2 > y + 40) { over += ar; break; } }
            }
            if (over < all * 0.3f && (on_mountain() || fabsf(at[i][1]) < 120 || (foot > -45 && foot < 120) || (size[i] > 2e7f && foot > -45 && foot < 200))) soil[i] = 1;
        }
        if (RD16(AREA_PLACE) == 44) for (i = 0; i < nf; i++) if (fminf(f[i].p[0][1], fminf(f[i].p[1][1], f[i].p[2][1])) > 555) soil[root(up, f[i].v[0])] = 1;      /* the beach lies lower, in many pieces */
        for (i = 0; i < nf; i++) if (f[i].rim) soil[root(up, f[i].v[0])] = 1;
        for (i = 0; i < nf; i++) if (soil[root(up, f[i].v[0])]) for (k = 0; k < 3; k++) { x0 = fminf(x0, f[i].p[k][0]); hix = fmaxf(hix, f[i].p[k][0]); z0 = fminf(z0, f[i].p[k][2]); hiz = fmaxf(hiz, f[i].p[k][2]); }
    }
    if (RD16(AREA_PLACE) == 15) { x0 -= 10 * STEP; z0 -= 10 * STEP; hix += 10 * STEP; hiz += 10 * STEP; }        /* the summit ends in the air: room for its edge */
    if (RD16(AREA_PLACE) == 44) hix += 10 * STEP;        /* so does the pier */
    x0 = floorf(x0 / STEP) * STEP; z0 = floorf(z0 / STEP) * STEP;
    { int w = (int)((hix - x0) / STEP) + 2, h = (int)((hiz - z0) / STEP) + 2, fresh; u32 now = RD32(SEASON - 2) ^ (u32)RD16(SEASON + 2) << 8;
      fresh = !t_track || anew || w != W || h != H || x0 != lox || z0 != loz || now != day;
      W = w; H = h; lox = x0; loz = z0;
      if (fresh) {              /* tracks last until the next day */
          int max = 0; static const float zero[4]; day = now; anew = 0; track_new = 1; gl.GetIntegerv(GL_MAX_TEXTURE_SIZE, &max);
          if (t_track) gl.DeleteTextures(1, &t_track);
          TW = (int)(W * STEP / FINE); TH = (int)(H * STEP / FINE); if (TW > max) TW = max; if (TH > max) TH = max;
          t_track = picture(GL_RG8, GL_RG, TW, TH, 0, 1, GL_CLAMP_TO_EDGE);
          gl.BindFramebuffer(GL_FRAMEBUFFER, track_fbo); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t_track, 0); gl.Disable(GL_SCISSOR_TEST); gl.ClearBufferfv(GL_COLOR, 0, zero);
          if (t_heap) gl.DeleteTextures(1, &t_heap);
          t_heap = picture(GL_R16F, GL_RED, HW = (int)(W * STEP / 8) > max ? max : (int)(W * STEP / 8), HH = (int)(H * STEP / 8) > max ? max : (int)(H * STEP / 8), 0, 1, GL_CLAMP_TO_EDGE);
          gl.BindFramebuffer(GL_FRAMEBUFFER, heap_fbo); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t_heap, 0); gl.ClearBufferfv(GL_COLOR, 0, zero); snow_heaps++; nlump = 0;
      } }
    free(ground); free(deep); ground = malloc(sizeof(float) * W * H); deep = calloc((size_t)W * H, sizeof *deep); wall = calloc((size_t)W * H, 1); gap = malloc(sizeof(float) * W * H);
    for (i = 0; i < W * H; i++) { ground[i] = 1e9f; gap[i] = 1e9f; }
    steep = calloc((size_t)W * H, 1); bare = calloc((size_t)W * H, 1); there = calloc((size_t)W * H, 1); lean = calloc((size_t)W * H, sizeof *lean);
    for (i = 0; i < nf; i++) if (soil[root(up, f[i].v[0])] && !f[i].own) {
        const float *a = f[i].p[0], *b = f[i].p[1], *c = f[i].p[2]; float tilt, det = (b[0] - a[0]) * (c[2] - a[2]) - (c[0] - a[0]) * (b[2] - a[2]); tilt = hypotf((b[1] - a[1]) * (c[2] - a[2]) - (c[1] - a[1]) * (b[2] - a[2]), (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1])) / fmaxf(fabsf(det), 1); int gx, gz;
        int gx0 = (int)((fminf(a[0], fminf(b[0], c[0])) - lox) / STEP), gx1 = (int)((fmaxf(a[0], fmaxf(b[0], c[0])) - lox) / STEP) + 1, gz0 = (int)((fminf(a[2], fminf(b[2], c[2])) - loz) / STEP), gz1 = (int)((fmaxf(a[2], fmaxf(b[2], c[2])) - loz) / STEP) + 1;
        for (gz = gz0; gz <= gz1 && gz < H; gz++) for (gx = gx0; gx <= gx1 && gx < W; gx++) {
            float x = lox + (gx + 0.5f) * STEP, z = loz + (gz + 0.5f) * STEP, l1 = ((x - a[0]) * (c[2] - a[2]) - (c[0] - a[0]) * (z - a[2])) / det, l2 = ((b[0] - a[0]) * (z - a[2]) - (x - a[0]) * (b[2] - a[2])) / det, y;
            if (l1 < -0.001f || l2 < -0.001f || l1 + l2 > 1.001f) continue;
            if (f[i].rim && !texel_at(f[i].tp, f[i].cl, (int)(f[i].uv[0][0] + (f[i].uv[1][0] - f[i].uv[0][0]) * l1 + (f[i].uv[2][0] - f[i].uv[0][0]) * l2), (int)(f[i].uv[0][1] + (f[i].uv[1][1] - f[i].uv[0][1]) * l1 + (f[i].uv[2][1] - f[i].uv[0][1]) * l2), 0)) continue;
            y = a[1] + (b[1] - a[1]) * l1 + (c[1] - a[1]) * l2; if (y < ground[gz * W + gx]) { ground[gz * W + gx] = y; bare[gz * W + gx] = f[i].bare; steep[gz * W + gx] = (u8)f[i].bank; lean[gz * W + gx] = fminf(tilt, 8); }
        }
    }
    if (npale) {        /* a bank painted white: the ground above it goes on by a square, so the snow comes down in front of it */
        float *top = malloc(sizeof(float) * W * H); for (i = 0; i < W * H; i++) top[i] = 1e9f;
        for (i = 0; i < npale; i++) for (k = 0; k <= 32; k++) {
            int gx = (int)((pale[i][0] + (pale[i][2] - pale[i][0]) * k / 32 - lox) / STEP - 0.5f), gz = (int)((pale[i][1] + (pale[i][3] - pale[i][1]) * k / 32 - loz) / STEP - 0.5f), a, b; float y = pale[i][4] + (pale[i][5] - pale[i][4]) * k / 32;
            for (b = -1; b <= 2; b++) for (a = -1; a <= 2; a++) if (gx + a >= 0 && gx + a < W && gz + b >= 0 && gz + b < H) { int q = (gz + b) * W + gx + a; lean[q] = 99; if (a >= 0 && a < 2 && b >= 0 && b < 2) top[q] = fminf(top[q], y); }
        }
        for (i = 0; i < W * H; i++) if (top[i] < ground[i] && ground[i] < 1e8f) ground[i] = top[i];
        free(top);
    }
    free(pale);
    for (i = 0; i < nwall; i++) {
        float dx = walls[i].x1 - walls[i].x0, dz = walls[i].z1 - walls[i].z0; int n = (int)(hypotf(dx, dz) / 16) + 1, a, b;
        for (k = 0; k <= n; k++) {
            float x = (walls[i].x0 + dx * k / n - lox) / STEP - 0.5f, z = (walls[i].z0 + dz * k / n - loz) / STEP - 0.5f; int gx = (int)x, gz = (int)z;
            for (b = -5; b <= 6; b++) for (a = -5; a <= 6; a++) if (gx + a >= 0 && gx + a < W && gz + b >= 0 && gz + b < H) { float d = hypotf(gx + a - x, gz + b - z) * STEP / walls[i].h; if (d < gap[(gz + b) * W + gx + a]) gap[(gz + b) * W + gx + a] = d; }
        }
    }
    if (RD16(AREA_PLACE) == 44) for (j = 0; j < H; j++) for (i = 0; i < W; i++) { int q = j * W + i; float y = water_floor(lox + (i + 0.5f) * STEP, loz + (j + 0.5f) * STEP); if (y < 1e8f && (ground[q] > 1e8f || (ground[q] > 555 && y < ground[q] + 14))) ground[q] = fminf(ground[q], y) - 13; }       /* the slope into the sea is ours */
    /* the ground is what can be reached from the level yard without a jump: not the rim of the pond, nor its water, nor the stable's floor */
    { int *line = malloc(sizeof(int) * W * H), head = 0, tail = 0, pass; float *raw = malloc(sizeof(float) * W * H); static const int DX[4] = { 1, -1, 0, 0 }, DZ[4] = { 0, 0, 1, -1 };
      memcpy(raw, ground, sizeof(float) * W * H);
      for (i = 0; i < W * H; i++) if (on_mountain() ? ground[i] < 1e8f : fabsf(ground[i]) < 0.5f || (RD16(AREA_PLACE) == 44 && ground[i] > 555 && ground[i] < 1e8f)) { wall[i] = 1; line[tail++] = i; }
      while (head < tail) {
          int c = line[head++], x = c % W, z = c / W;
          for (k = 0; k < 4; k++) { int a = x + DX[k], b = z + DZ[k], q = b * W + a; if (a < 0 || b < 0 || a >= W || b >= H || wall[q] || ground[q] > 1e8f || fabsf(ground[q] - ground[c]) > (on_farm() ? 26 : fmaxf(on_mountain() ? 26 : 45, 42 * fminf(fminf(lean[q], lean[c]), 2)))) continue; wall[q] = 1; line[tail++] = q; }
      }
      if (!on_farm() && !on_mountain() && RD16(AREA_PLACE) != 44) for (i = 0; i < W * H; i++) if (!wall[i] && ground[i] > -200 && ground[i] < 800) wall[i] = 1;        /* the land across the river, which nothing joins to this side */
      for (i = 0; i < W * H; i++) if (!wall[i]) ground[i] = 1e9f;
      if (RD16(AREA_PLACE) == 44) {        /* no curtain from the pier down to the sand below it */
          u8 *low = calloc((size_t)W * H, 1); int a, b;
          for (j = 3; j < H - 3; j++) for (i = 3; i < W - 3; i++) if (ground[j * W + i] < 1e8f) for (b = -3; b <= 3; b++) for (a = -3; a <= 3; a++) { float o = ground[(j + b) * W + i + a]; if (lox + i * STEP > 200 && loz + j * STEP > 2600 && o < 1e8f && ground[j * W + i] - o > 28 * (abs(a) + abs(b)) + 60) low[j * W + i] = 1; }
          for (i = 0; i < W * H; i++) if (low[i] || lox + (i % W) * STEP > 5380 || (lox + (i % W + 0.5f) * STEP > 1400 && loz + (i / W + 0.5f) * STEP > 4000) || (ground[i] > 470 && ground[i] < 490 && lox + (i % W) * STEP > -1000 && loz + (i / W) * STEP > 3800 && loz + (i / W) * STEP < 5900)) { ground[i] = 1e9f; wall[i] = 3; }        /* nor any out at sea, below the ship, or on the porch of the hut: the game has painted that */
          free(low);
      }
      if (!on_farm()) for (j = 0; j < H; j++) for (i = 0; i < W; i++) if (water_covers(lox + (i + 0.5f) * STEP, loz + (j + 0.5f) * STEP) && !(raw[j * W + i] < 1e8f && RD16(AREA_PLACE) == 44)) { wall[j * W + i] = 3; ground[j * W + i] = 1e9f; }
      for (i = 0; i < nf; i++) if (!soil[root(up, f[i].v[0])] && f[i].p[0][1] > 5 && !on_mountain()) {          /* water is a piece of its own */
          const float *a = f[i].p[0], *b = f[i].p[1], *c = f[i].p[2]; float det = (b[0] - a[0]) * (c[2] - a[2]) - (c[0] - a[0]) * (b[2] - a[2]); int gx, gz, gx0 = (int)((fminf(a[0], fminf(b[0], c[0])) - lox) / STEP), gz0 = (int)((fminf(a[2], fminf(b[2], c[2])) - loz) / STEP);
          for (gz = gz0 < 0 ? 0 : gz0; gz < H && loz + gz * STEP < fmaxf(a[2], fmaxf(b[2], c[2])); gz++) for (gx = gx0 < 0 ? 0 : gx0; gx < W && lox + gx * STEP < fmaxf(a[0], fmaxf(b[0], c[0])); gx++) {
              float x = lox + (gx + 0.5f) * STEP, z = loz + (gz + 0.5f) * STEP, l1 = ((x - a[0]) * (c[2] - a[2]) - (c[0] - a[0]) * (z - a[2])) / det, l2 = ((b[0] - a[0]) * (z - a[2]) - (x - a[0]) * (b[2] - a[2])) / det;
              if (l1 > -0.001f && l2 > -0.001f && l1 + l2 < 1.001f && wall[gz * W + gx] != 1) wall[gz * W + gx] = 3;
          }
      }
      for (pass = 0; pass < 6; pass++) {        /* under what stands on it the ground goes on a little */
          int from = 0; for (i = 0; i < tail; i++) line[from++] = line[i];
          tail = 0;
          for (i = 0; i < from; i++) { int c = line[i], x = c % W, z = c / W; for (k = 0; k < 4; k++) { int a = x + DX[k], b = z + DZ[k], q = b * W + a; if (a < 0 || b < 0 || a >= W || b >= H || wall[q]) continue; wall[q] = raw[q] < 1e8f && raw[q] > ground[c] + 5 ? 3 : 2; ground[q] = ground[c]; line[tail++] = q; } }
      }
      for (i = 0; i < W * H; i++) if (!wall[i] && raw[i] < 1e8f && raw[i] > 5) wall[i] = 3;
      for (j = 2; j < H - 2; j++) for (i = 2; i < W - 2; i++) if (wall[j * W + i] == 2 || ground[j * W + i] < -25) { int a, b; for (b = -2; b <= 2; b++) for (a = -2; a <= 2; a++) if (wall[(j + b) * W + i + a] == 3) { wall[j * W + i] = 4; if (ground[j * W + i] > 1e8f) ground[j * W + i] = 0; } }
      if (on_farm()) for (j = 0; j < H; j++) for (i = 0; i < W; i++) {         /* the snow lies against the pond's rim, not on its slope */
          float x = lox + i * STEP, z = loz + j * STEP; int q = j * W + i;
          if (x > -7500 && x < -5450 && z > -4950 && z < -2650 && ground[q] < -1) ground[q] = 0;
      }
      free(line); free(raw); }
    lowest = highest = 0; wetland = calloc((size_t)W * H, 1);
    for (j = 0; j < H; j++) for (i = 0; i < W; i++) { int a, b; if (ground[j * W + i] < 1e8f) { if (RD16(AREA_PLACE) != 44) { lowest = fmaxf(lowest, ground[j * W + i]); highest = fminf(highest, ground[j * W + i]); } } else if (wall[j * W + i] == 3) for (b = j - 16 < 0 ? 0 : j - 16; b <= j + 16 && b < H; b += 2) for (a = i - 16 < 0 ? 0 : i - 16; a <= i + 16 && a < W; a++) wetland[b * W + a] = 1; }
    for (j = 1; j < H; j += 2) memcpy(wetland + (size_t)j * W, wetland + (size_t)(j - 1) * W, W);
    for (j = 0; j < H; j++) for (i = 0; i < W; i++) {
        float y = ground[j * W + i], x = lox + (i + 0.5f) * STEP, z = loz + (j + 0.5f) * STEP, d = 26, g = gap[j * W + i], k_ = RD16(AREA_PLACE) == 44 ? (y - 690) / 85 : on_mountain() || !(on_farm() || wetland[j * W + i]) ? 0 : (y - 25) / 60;
        there[j * W + i] = y < 1e8f && !((wall[j * W + i] == 2 || (wall[j * W + i] == 4 && y == 0)) && RD16(AREA_PLACE) >= 13 && RD16(AREA_PLACE) <= 15);
        if (y > 1e8f) { ground[j * W + i] = 0; continue; }          /* no ground: a building stands there */
        d *= k_ < 0 ? 1 : k_ > 1 ? 0 : (1 - k_) * (1 - k_);         /* down the river bank it gets thin */
        d += 58 * expf(-g * g / 11000) * (0.70f + 1.1f * snow_noise(x * 0.8f, z * 0.8f));
        deep[j * W + i] = wall[j * W + i] > 2 || bare[j * W + i] || !there[j * W + i] ? 0 : d;          /* water, or a hole, or its edge */
    }
    free(wetland);
    if (on_mountain()) {        /* on a steep slope it needs more to lie as thick; growing softly, or every triangle shows */
        float *m = malloc(sizeof(float) * W * H), *n = malloc(sizeof(float) * W * H); enum { R = 5 }; int pass, r;
        for (i = 0; i < W * H; i++) m[i] = lean[i] < 9 ? fminf(26, 22 * fmaxf(lean[i] - 0.7f, 0)) : 0;
        for (pass = 0; pass < 4; pass++) { int step = pass & 1 ? W : 1;
            for (j = 0; j < H; j++) for (i = 0; i < W; i++) { float sum = 0; int at_ = pass & 1 ? j : i, end = pass & 1 ? H : W; for (r = -R; r <= R; r++) if (at_ + r >= 0 && at_ + r < end) sum += m[j * W + i + r * step]; n[j * W + i] = sum / (2 * R + 1); }
            { float *t_ = m; m = n; n = t_; } }
        for (i = 0; i < W * H; i++) if (deep[i] > 0) deep[i] += m[i];
        free(m); free(n);
    }
    /* in front of a doorstep nobody lets it drift; everything above is a roof, a sign, a stair */
    for (i = 0; i < nv; i++) if (up[i] == i && !soil[i]) {
        int n = 0; float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f }, *tri;
        for (j = 0; j < nf; j++) if (root(up, f[j].v[0]) == i) { n += 3; for (k = 0; k < 9; k++) { float q = f[j].p[k / 3][k % 3]; lo[k % 3] = fminf(lo[k % 3], q); hi[k % 3] = fmaxf(hi[k % 3], q); } }
        if (hi[1] > -100) {
            if (hi[1] > -100 && hi[1] < -20) for (j = (int)fmaxf((lo[2] - loz - 200) / STEP, 0); j < H && j < (hi[2] - loz + 200) / STEP; j++) for (k = (int)fmaxf((lo[0] - lox - 200) / STEP, 0); k < W && k < (hi[0] - lox + 200) / STEP; k++) { float x = lox + (k + 0.5f) * STEP, z = loz + (j + 0.5f) * STEP, dx = fmaxf(fmaxf(lo[0] - x, x - hi[0]), 0), dz = fmaxf(fmaxf(lo[2] - z, z - hi[2]), 0), d = hypotf(dx, dz); if (d < 190 && deep[j * W + k] > 14) deep[j * W + k] = fminf(deep[j * W + k], 14 + d * 0.06f); }
            continue;
        }
        tri = malloc(sizeof(float) * 3 * n); n = 0;
        for (j = 0; j < nf; j++) if (root(up, f[j].v[0]) == i && !f[j].own) { memcpy(tri + n * 3, f[j].p, 36); n += 3; }
        if (n) caps_add((const float (*)[3])tri, n); free(tri);
    }
    if (on_farm()) {       /* the stones around the pond */
        float (*rim)[3] = malloc(sizeof *rim * nf * 3); int n = 0;
        for (j = 0; j < nf; j++) if (root(up, f[j].v[0]) == biggest) { const face_t *q = &f[j]; int in = 1; for (k = 0; k < 3; k++) if (q->p[k][1] > -25 || q->p[k][1] < -75 || q->p[k][0] < -7500 || q->p[k][0] > -5450 || q->p[k][2] < -4950 || q->p[k][2] > -2650) in = 0; if (in) { memcpy(rim[n], q->p, 36); n += 3; } }
        if (n) caps_add((const float (*)[3])rim, n);
        free(rim);
    }
    caps_done(); ground_made++;
    if (t_area) gl.DeleteTextures(1, &t_area);
    if (t_rim) gl.DeleteTextures(1, &t_rim); t_rim = 0;
    { float *rg = calloc((size_t)W * H, 8), *all = calloc((size_t)W * H, 16); open_ = 0; for (i = 0; i < W * H; i++) { rg[i * 2] = ground[i]; rg[i * 2 + 1] = deep[i]; } if (RD16(AREA_PLACE) == 15) for (i = 0; i < W * H; i++) if (i < W * 2 || i >= W * (H - 2) || i % W < 2 || i % W >= W - 2) rg[i * 2 + 1] = 0;        /* beyond the summit there is nothing */
      if (RD16(AREA_PLACE) >= 12 && RD16(AREA_PLACE) <= 15) cliffs(ground, deep, there, bare, lean, rg); for (i = 0; i < W * H; i++) { all[i * 4] = rg[i * 2]; all[i * 4 + 1] = rg[i * 2 + 1]; all[i * 4 + 2] = open_ ? open_[i] : 0; } t_area = picture(GL_RGBA32F, GL_RGBA, W, H, all, 1, GL_CLAMP_TO_EDGE); free(rg); free(all); free(open_); open_ = 0; }
    free(soil); free(f); free(at); free(up); free(size); free(hash); free(walls); free(wall); free(bare); free(steep); free(there); free(lean); free(gap);
    rt_log("snow: %d x %d spots of ground, tracks %d x %d, %.1f ms\n", W, H, TW, TH, (SDL_GetPerformanceCounter() - t0) * 1000.0 / SDL_GetPerformanceFrequency());
}
static float snow_deep(float x, float z);
static float heaped(float d, float x, float z) { return d < 0.5f ? 0 : fmaxf(d + (26 * snow_noise(x * 1500 / 3300, z * 1500 / 3300) + 9 * snow_noise(z * 1500 / 1150 + 450, x * 1500 / 1150 + 450)) * (d > 18 ? 1 : d / 18), 0); }      
float snow_top(float x, float z) { return heaped(snow_deep(x, z), x, z); }      /* for who stands on it */
static float snow_whole(float x, float z);
float snow_untouched(float x, float z) { return heaped(snow_whole(x, z), x, z); }
static float snow_deep(float x, float z) { float d = snow_whole(x, z); if (d > 0) d *= thaw_left(x, z); return d; }
static float snow_whole(float x, float z) { int i = (int)floorf((x - lox) / STEP), j = (int)floorf((z - loz) / STEP); return deep && i >= 0 && i < W && j >= 0 && j < H ? deep[j * W + i] : 0; }

/* ------------------------------------------------------------ tracks */
typedef struct { float x, z, dx, dz, len, wide; int kind; float deep; } print_t;
static print_t todo[6000]; static int ntodo;
static float walker_y;
void snow_press(float x, float z, float dx, float dz, float len, float wide, int kind, float much) { if (ntodo < 6000 && snow_ready() && snow_deep(x, z) > 4) todo[ntodo++] = (print_t){ x, z, dx, dz, len, wide, kind, much }; }
static void press(float x, float z, float dx, float dz, float len, float wide, int kind) { if (!snow_ready() && !sand_ready()) { if (mud_soft()) mud_press(x, walker_y, z, dx, dz, len, wide, tracks_plain(kind)); } else if (sand_ready()) sand_press(x, z, dx, dz, len, wide, tracks_plain(kind)); else snow_press(x, z, dx, dz, len, wide, kind, 1); }

static struct { int on, foot, wants; float x, z, gone, dx, dz; } hero;
static void crunch(float run, int sandy);
void snow_print(float x, float z, float dx, float dz, float len, float wide) { if (snow_ready()) press(x, z, dx, dz, len, wide, 1); }
void snow_heap(float x, float z, float r, float high, float seed) { if (nlump < 2048 && snow_ready() && snow_deep(x, z) > 4) { lump[nlump].x = x; lump[nlump].z = z; lump[nlump].r = r; lump[nlump].high = high; lump[nlump++].seed = seed; } }
float snow_ground(float x, float z) { int i = (int)floorf((x - lox) / STEP), j = (int)floorf((z - loz) / STEP); return ground && snow_deep(x, z) > 4 && i >= 0 && i < W && j >= 0 && j < H ? ground[j * W + i] : 1e6f; }
float snow_melt(void) { float a = melted; melted = 1; return a; }
static int soft(float x, float z) { return sand_ready() ? sand_at(x, z) : snow_ready() && snow_deep(x, z) > 4; }     /* does a foot leave a print there? */
static void hero_step(void) {       /* every vertical blank */
    float x = (float)(s32)RD32(HERO + 256), z = (float)(s32)RD32(HERO + 264), dx = x - hero.x, dz = z - hero.z, d = hypotf(dx, dz); int ok = (snow_ready() || sand_ready()) && !(RD32(HERO + 108) & NOTRACK);
    if (!ok || !hero.on || d > 400) { hero.on = ok; hero.x = x; hero.z = z; hero.gone = STRIDE / 2; hero.wants = 0; return; }
    if (d > 0.5f) { hero.dx = dx / d; hero.dz = dz / d; hero.gone += d; hero.x = x; hero.z = z; }
    if (hero.wants) { hero.wants = 0; if (hero.gone > STRIDE * 0.45f) hero.gone = STRIDE; else hero.gone = 0; }      /* the game heard a step: keep time with it */
    if (hero.gone >= STRIDE && (hero.dx || hero.dz)) {
        float s = hero.foot ? 34 : -34; hero.foot ^= 1; hero.gone = 0;
        press(x - hero.dz * s, z + hero.dx * s, hero.dx + 0.14f * -hero.dz * (s > 0 ? 1 : -1), hero.dz + 0.14f * hero.dx * (s > 0 ? 1 : -1), 58, 29, 0);
        if (soft(x, z)) crunch(d, sand_ready());
    }
}

/* the game's own step on the farm, number 72, is the same on grass and on snow */
static int snow_log(void) { static int on = -1; if (on < 0) on = getenv("HMBTN_SNOWLOG") != 0; return on; }
extern int games_quiet;
void f_8001fabc_orig(void);
HOOK_FN(8001fabc, sound_play) {
    { extern int port_first; extern int fest_same(void); if (games_quiet || (!port_first && fest_same())) { V0 = ~0u; return; } }        /* two games on one computer: a scene both see is heard once */
    { static int say = -1; if (say < 0) say = getenv("HMBTN_PLAYLOG") != 0; if (say) rt_log("sound: %d called from %08x, blank %u\n", (s16)A0, RA, vblank_count); }
    if (snow_log()) rt_log("sound: %d, he does %x\n", (s16)A0, RD32(HERO + 108));
    if ((s16)A0 == 0x48 && soft((float)(s32)RD32(HERO + 256), (float)(s32)RD32(HERO + 264))) { hero.wants = 1; V0 = 0; return; }
    if ((s16)A0 == 0x48 && steps_sound()) { V0 = 0; return; }
    if (!hear_game((s16)A0, RA)) { V0 = 0; return; }
    f_8001fabc_orig();
}
/* its footprints: ten small pictures that follow the player */
void o11_800cdfac_orig(void);
OVL_HOOK(11, 800cdfac, player_draw_slow_trail) { if (snow_ready() || sand_ready()) { V0 = 0; return; } o11_800cdfac_orig(); }

/* everybody else: whoever has a round dot under him and moves leaves tracks, by his size */
static struct { float x, z, lastx, lastz, size; int foot; u32 seen; } walker[24];
static int tracks_log(void) { static int on = -1; if (on < 0) on = getenv("HMBTN_TRACKLOG") != 0; return on; }
void walkers(const view_t *v) {
    int i, j, k; float eye[3], hx = (float)(s32)RD32(HERO + 256), hz = (float)(s32)RD32(HERO + 264); static int log_on = -1; static u32 once;
    if (once == vblank_count) return; once = vblank_count;       /* each belongs to one dot */
    if (log_on < 0) log_on = getenv("HMBTN_SNOWLOG") != 0;
    for (i = 0; i < 3; i++) eye[i] = -(v->back[i] * v->t[0] + v->back[3 + i] * v->t[1] + v->back[6 + i] * v->t[2]);
    for (i = 0; i < glr_nshadow; i++) {
        float s[3] = { glr_shadow[i][0] - v->ox, glr_shadow[i][1] - v->oy, v->h }, d[3], g, x, z, size, best = 260; int w = -1, old = 0;
        for (k = 0; k < 3; k++) d[k] = v->back[k] * s[0] + v->back[3 + k] * s[1] + v->back[6 + k] * s[2];
        if (d[1] < 1e-3f) continue;
        g = flats_ground(eye, d, glr_shadow_away[i] / v->h); x = eye[0] + d[0] * g; z = eye[2] + d[2] * g; walker_y = eye[1] + d[1] * g; size = glr_shadow_size[i] * g;
        if (log_on && vblank_count % 100 < 2) rt_log("snow: dot at %.0f %.0f size %.0f, player %.0f %.0f\n", x, z, size, hx, hz);
        if (hypotf(x - hx, z - hz) < 130) continue;
        for (j = 0; j < 24; j++) { float q = hypotf(walker[j].x - x, walker[j].z - z); if (walker[j].seen && walker[j].seen != vblank_count && vblank_count - walker[j].seen < 90 && q < best && fabsf(walker[j].size - size) < 40) { best = q; w = j; } if (walker[j].seen < walker[old].seen) old = j; }
        if (w < 0) { walker[old].x = walker[old].lastx = x; walker[old].z = walker[old].lastz = z; walker[old].size = size; walker[old].seen = vblank_count; continue; }
        { float dx = x - walker[w].lastx, dz = z - walker[w].lastz, l = hypotf(dx, dz), stride; int n = 0; const gait_t *g_; if (l < 40) { walker[w].x = x; walker[w].z = z; walker[w].seen = vblank_count; continue; } g_ = tracks_of(x, z, size); if (tracks_log() && l >= g_->step) rt_log("walks: kind %d len %.0f at %.0f %.0f blank %u\n", g_->kind, g_->len, x, z, vblank_count); stride = g_->step; if (g_->animal && snow_ready() && !port_tracks) { walker[w].lastx = x; walker[w].lastz = z; l = 0; }
          while (l >= stride && n++ < 6) {
              float ux = dx / l, uz = dz / l, side = (walker[w].foot ? 1 : -1) * g_->side; walker[w].foot ^= 1;
              walker[w].lastx += ux * stride; walker[w].lastz += uz * stride;
              press(walker[w].lastx - uz * side, walker[w].lastz + ux * side, ux, uz, g_->len, g_->wide, g_->kind);
              if (g_->back > 0) press(walker[w].lastx + uz * side * 0.9f - ux * stride * g_->back, walker[w].lastz - ux * side * 0.9f - uz * stride * g_->back, ux, uz, g_->len * .92f, g_->wide * .92f, g_->kind);
              dx = x - walker[w].lastx; dz = z - walker[w].lastz; l = hypotf(dx, dz);
          } }
        walker[w].x = x; walker[w].z = z; walker[w].seen = vblank_count;
    }
}

static void track_map(GLuint p) { gl.Uniform4f(gl.GetUniformLocation(p, "u_tmap"), lox, loz, 1 / (W * STEP), 1 / (H * STEP)); }
void snow_step(const view_t *v) {
    static int strip; static u32 last; int i, falls = snow_falls(), rows = TH / 64 + 1, turns = (int)(vblank_count - last);
    if (area_tmd) snow_area(area_tmd);
    thaw_step(W, H, lox, loz, STEP, ground, deep, ground_made);
    if (!t_track) return;
    if (getenv("HMBTN_SNOWLOG") && vblank_count % 60 < 2) rt_log("snow: %d dots, first %.0f %.0f %.1f %.1f\n", glr_nshadow, glr_shadow[0][0], glr_shadow[0][1], glr_shadow[0][2], glr_shadow[0][3]);
    walkers(v); tracks_step(track_new); track_new = 0;
    gl.BindFramebuffer(GL_FRAMEBUFFER, track_fbo); gl.Viewport(0, 0, TW, TH); gl.Disable(GL_DEPTH_TEST); gl.DepthMask(0); gl.Enable(GL_BLEND); gl.BindVertexArray(vao);
    if (turns < 0 || turns > 40000) turns = 40000;
    if (falls && turns) {           /* fresh snow fills them, a strip at a time */
        gl.Enable(GL_SCISSOR_TEST); gl.BlendEquationSeparate(GL_FUNC_REVERSE_SUBTRACT, GL_FUNC_REVERSE_SUBTRACT); gl.BlendFuncSeparate(GL_ONE, GL_ONE, GL_ONE, GL_ONE); gl.UseProgram(cprog);
        { float a = (falls == 2 ? 5.01f : 2.01f) / 255;
          if (turns > 128) { float all = fminf(a * (turns / 128), 1); gl.Uniform4f(gl.GetUniformLocation(cprog, "u_much"), all, all, 0, 0); gl.Scissor(0, 0, TW, TH); gl.DrawArrays(GL_TRIANGLES, 0, 3); turns %= 128; }        /* he was away while it snowed */
          gl.Uniform4f(gl.GetUniformLocation(cprog, "u_much"), a, a, 0, 0); }
        for (i = 0; i < (turns + 1) / 2; i++) { gl.Scissor(0, strip * rows, TW, rows); gl.DrawArrays(GL_TRIANGLES, 0, 3); strip = (strip + 1) % 64; }
        gl.Disable(GL_SCISSOR_TEST);
    }
    {   static int turns_; turns_ = falls ? turns_ + turns : 0;
        if (turns_ >= 240) {        /* and it evens the heaps out: half of them are left after three minutes, in a blizzard after one */
            float a = powf(0.5f, turns_ / (falls == 2 ? 3600.0f : 10800.0f)); turns_ = 0; melted *= a; gl.BindFramebuffer(GL_FRAMEBUFFER, heap_fbo); gl.Viewport(0, 0, HW, HH);
            gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_ZERO, GL_SRC_COLOR, GL_ZERO, GL_SRC_COLOR); gl.UseProgram(cprog); gl.Uniform4f(gl.GetUniformLocation(cprog, "u_much"), a, a, a, a); gl.DrawArrays(GL_TRIANGLES, 0, 3);
            gl.BindFramebuffer(GL_FRAMEBUFFER, track_fbo); gl.Viewport(0, 0, TW, TH);
        } }
    last = vblank_count;
    if (nlump) {
        int k; for (k = 0; k < 2; k++) {        /* first the tracks under it go, then it lies there */
            GLuint p = k ? hprog : tprog; gl.BindFramebuffer(GL_FRAMEBUFFER, k ? heap_fbo : track_fbo); gl.Viewport(0, 0, k ? HW : TW, k ? HH : TH); gl.BlendFuncSeparate(GL_ONE, GL_ONE, GL_ONE, GL_ONE);
            if (k) gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); else gl.BlendEquationSeparate(GL_FUNC_REVERSE_SUBTRACT, GL_FUNC_REVERSE_SUBTRACT);
            gl.UseProgram(p); track_map(p); gl.Uniform2f(gl.GetUniformLocation(p, "u_way"), 1, 0); if (!k) gl.Uniform1i(gl.GetUniformLocation(p, "u_kind"), 3);
            for (i = 0; i < nlump; i++) { gl.Uniform4f(gl.GetUniformLocation(p, "u_print"), lump[i].x, lump[i].z, lump[i].r, lump[i].r); gl.Uniform1f(gl.GetUniformLocation(p, "u_seed"), lump[i].seed); if (k) gl.Uniform1f(gl.GetUniformLocation(p, "u_high"), lump[i].high); gl.DrawArrays(GL_TRIANGLES, 0, 6); }
        }
        nlump = 0; gl.BindFramebuffer(GL_FRAMEBUFFER, track_fbo); gl.Viewport(0, 0, TW, TH);
    }
    if (ntodo) {
        gl.BlendEquationSeparate(GL_MAX, GL_MAX); gl.UseProgram(tprog); track_map(tprog);
        for (i = 0; i < ntodo; i++) {
            const print_t *p = &todo[i]; float l = hypotf(p->dx, p->dz); if (l < 1e-4f) continue;
            gl.Uniform4f(gl.GetUniformLocation(tprog, "u_print"), p->x, p->z, p->len, p->wide); gl.Uniform2f(gl.GetUniformLocation(tprog, "u_way"), p->dx / l, p->dz / l);
            gl.Uniform1i(gl.GetUniformLocation(tprog, "u_kind"), p->kind); gl.Uniform1f(gl.GetUniformLocation(tprog, "u_seed"), fmodf(fabsf(p->x * 0.37f + p->z * 0.21f), 6.28f)); gl.Uniform1f(gl.GetUniformLocation(tprog, "u_deep"), p->deep);
            gl.DrawArrays(GL_TRIANGLES, 0, 6);
        }
        ntodo = 0; gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
    }
    gl.Disable(GL_BLEND); gl.DepthMask(1);
}

/* ------------------------------------------------------------ drawing */
void snow_uniforms(GLuint p, const view_t *v, int sunny, int trees) {
    static const float still[3] = { -0.60f, -0.75f, -0.28f }; const float *s = sunny ? sun_dir : still; int cloudy = RD16(WEATHER) != 0;
    gl.UseProgram(p);
    if (sunny) sun_uniforms(p); else gl.Uniform4f(gl.GetUniformLocation(p, "u_sunk"), 0, 1, 1, 1);
    if (trees && !sunny) tree_shadow_uniforms(p); else gl.Uniform1i(gl.GetUniformLocation(p, "u_trees"), 0);
    gl.UniformMatrix3fv(gl.GetUniformLocation(p, "u_r"), 1, 1, v->m); gl.Uniform3f(gl.GetUniformLocation(p, "u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(gl.GetUniformLocation(p, "u_p"), v->ox, v->oy, v->h);
    gl.Uniform3f(gl.GetUniformLocation(p, "u_sunny"), s[0], s[1], s[2]);
    gl.Uniform4f(gl.GetUniformLocation(p, "u_day"), sunny ? sun_power : 1, blizzard_ready() ? 2.0f : cloudy ? 1.0f : 0.0f, (vblank_count % 1000000) / 60.0f, 11.6f / v->s);
    gl.Uniform1i(gl.GetUniformLocation(p, "u_ovals"), glr_nshadow); if (glr_nshadow) gl.Uniform4fv(gl.GetUniformLocation(p, "u_oval"), glr_nshadow, glr_shadow[0]);
    gl.ActiveTexture(GL_TEXTURE10); gl.BindTexture(GL_TEXTURE_2D, t_grain); gl.ActiveTexture(GL_TEXTURE0);
}
static void area_map(GLuint p) {
    gl.Uniform4f(gl.GetUniformLocation(p, "u_map"), lox, loz, 1 / (W * STEP), 1 / (H * STEP)); track_map(p);
    gl.ActiveTexture(GL_TEXTURE5); gl.BindTexture(GL_TEXTURE_2D, t_area); gl.ActiveTexture(GL_TEXTURE6); gl.BindTexture(GL_TEXTURE_2D, t_track); gl.ActiveTexture(GL_TEXTURE12); gl.BindTexture(GL_TEXTURE_2D, t_heap); gl.ActiveTexture(GL_TEXTURE0);
}

void snow_draw(const view_t *v, int sunny, int trees) {
    float eye[3], U[2], V[2], l, lo[2] = { 1e9f, 1e9f }, hi[2] = { -1e9f, -1e9f }, high = -340, deepest = 90; int i, j, nx, nz;
    if (!t_area) return;
    /* the net lies the way the camera looks, its knots always at the same places */
    for (i = 0; i < 3; i++) eye[i] = -(v->back[i] * v->t[0] + v->back[3 + i] * v->t[1] + v->back[6 + i] * v->t[2]);
    { float a_, b_; land_range(&a_, &b_); if (on_mountain()) { high = a_; deepest = b_ + 30; } else if (!on_farm()) { deepest = fmaxf(deepest, lowest + 30); high = fminf(high, highest - 200); } }        /* the land beyond a bank lies lower */
    l = hypotf(v->m[0], v->m[2]); if (l < 0.01f) return;
    U[0] = v->m[0] / l; U[1] = v->m[2] / l; V[0] = -U[1]; V[1] = U[0];
    for (j = 0; j < 4; j++) {
        float s[3] = { (j & 1 ? v->x2 + 6 : v->x1 - 6) - v->ox, (j & 2 ? v->y2 + 6 : v->y1 - 6) - v->oy, v->h }, d[3], g, a, b; int h;
        for (i = 0; i < 3; i++) d[i] = v->back[i] * s[0] + v->back[3 + i] * s[1] + v->back[6 + i] * s[2];
        for (h = 0; h < 2; h++) {
            g = d[1] > 1e-3f ? ((h ? high : deepest) - eye[1]) / d[1] : 1e9f; if (h && g < 0 && on_mountain()) g = 0;        /* snow higher than the eye: from right under it */
            { float most = on_farm() || on_mountain() ? 16000 : 21000; if (g < 0 || g * v->h > most) g = most / v->h; }
            a = (eye[0] + d[0] * g) * U[0] + (eye[2] + d[2] * g) * U[1]; b = (eye[0] + d[0] * g) * V[0] + (eye[2] + d[2] * g) * V[1];
            lo[0] = fminf(lo[0], a); hi[0] = fmaxf(hi[0], a); lo[1] = fminf(lo[1], b); hi[1] = fmaxf(hi[1], b);
        }
    }
    { float step = NET * (!on_farm() ? fmaxf(1, ceilf(fmaxf(hi[0] - lo[0], hi[1] - lo[1]) / NET / 1390)) : 1);
    for (i = 0; i < 2; i++) lo[i] = floorf(lo[i] / step) * step;
    nx = (int)((hi[0] - lo[0]) / step) + 2; nz = (int)((hi[1] - lo[1]) / step) + 2; if (nx > 1400) nx = 1400; if (nz > 1400) nz = 1400;
    gl.Viewport(-v->x1 * v->s, -v->y1 * v->s, 1024 * v->s, 512 * v->s);
    gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL); gl.DepthMask(1); gl.Disable(GL_BLEND);
    snow_uniforms(prog, v, sunny, trees); area_map(prog); thaw_uniforms(prog, 0); gl.Uniform1f(gl.GetUniformLocation(prog, "u_lift"), thaw_lift());
    { float net[2][4] = { { lo[0] * U[0] + lo[1] * V[0], lo[0] * U[1] + lo[1] * V[1], step * U[0], step * U[1] }, { step * V[0], step * V[1], 0, 0 } }; gl.Uniform1f(gl.GetUniformLocation(prog, "u_hills"), t_rim ? 2.0f : on_mountain() || (!on_farm() && RD16(AREA_PLACE) != 44)); if (t_rim) { gl.ActiveTexture(GL_TEXTURE11); gl.BindTexture(GL_TEXTURE_2D, t_rim); gl.ActiveTexture(GL_TEXTURE0); } gl.Uniform4fv(gl.GetUniformLocation(prog, "u_net"), 2, net[0]); } }
    gl.BindVertexArray(vao); gl.DrawArraysInstancedBaseInstance(GL_TRIANGLE_STRIP, 0, 2 * nx, nz, 0);
    caps_draw(v, sunny, trees); icicles_draw(v, sunny); thaw_draw(v, sunny, trees);
}

void snow_fall(const view_t *v) {
    float eye[3], ahead, wild = snow_falls() == 2 ? 1.0f : 0.0f, blow = (wild ? 1500.0f : 420.0f) * wind_strength; int i; const float *m = v->m; static float run[2]; static u32 last; float dt = (vblank_count - last) / 60.0f;
    if (!t_area || !snow_falls()) return;
    last = vblank_count; if (dt > 1 || dt < 0) dt = 1;
    run[0] = fmodf(run[0] + dt * (900 + 900 * wind_strength) / 5200, 1); run[1] = fmodf(run[1] + dt * (1100 + 1300 * wind_strength) / 2300, 1);
    gl.Enable(GL_BLEND); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE); gl.DepthMask(0); gl.BindVertexArray(vao);
    if (wild) {
        gl.Viewport(0, 0, (v->x2 - v->x1) * v->s, (v->y2 - v->y1) * v->s); gl.Disable(GL_DEPTH_TEST); snow_uniforms(vprog, v, 0, 0);
        gl.Uniform3f(gl.GetUniformLocation(vprog, "u_org"), v->x1 * v->s, v->y1 * v->s, v->s); gl.Uniform4f(gl.GetUniformLocation(vprog, "u_air"), wind_dir[0], wind_dir[1], 0, 1); gl.Uniform2f(gl.GetUniformLocation(vprog, "u_run"), run[0], run[1]);
        gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D, glr_depth()); gl.ActiveTexture(GL_TEXTURE0); gl.DrawArrays(GL_TRIANGLES, 0, 3);
    }
    for (i = 0; i < 3; i++) eye[i] = -(v->back[i] * v->t[0] + v->back[3 + i] * v->t[1] + v->back[6 + i] * v->t[2]);
    { float level = on_mountain() ? (float)(s32)RD32(0x80071B04) : 0; ahead = m[7] > 0.05f ? (level - eye[1]) / m[7] : 9000; }
    gl.UseProgram(fprog); gl.UniformMatrix3fv(gl.GetUniformLocation(fprog, "u_r"), 1, 1, m); gl.Uniform3f(gl.GetUniformLocation(fprog, "u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(gl.GetUniformLocation(fprog, "u_p"), v->ox, v->oy, v->h);
    gl.Uniform3f(gl.GetUniformLocation(fprog, "u_box"), eye[0] + m[6] * ahead - m[6] * 900, eye[2] + m[8] * ahead - m[8] * 900, 7600);
    gl.Uniform4f(gl.GetUniformLocation(fprog, "u_air"), wind_dir[0] * blow, wind_dir[1] * blow, (vblank_count % 1000000) / 60.0f, wild); gl.Uniform1f(gl.GetUniformLocation(fprog, "u_dot"), 1.0f / v->s); area_map(fprog);
    gl.Viewport(-v->x1 * v->s, -v->y1 * v->s, 1024 * v->s, 512 * v->s); gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL);
    gl.DrawArraysInstancedBaseInstance(GL_TRIANGLES, 0, 6, (wild ? 15000 : 6500) * port_amount[AM_SNOWFALL] / 100, 0);
    gl.Disable(GL_BLEND); gl.DepthMask(1);
}

/* ------------------------------------------------------------ the sound of a step */
/* Snow is pressed together: hundreds of crystals break, first under the heel, then under the toes. */
#define KINDS 6
#define LONG 17640
static float *crisp[KINDS], *shuffle[KINDS]; static struct { const float *w; int at; float vol; } foot[8];
static u32 seed = 77; static float chance(void) { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 16777216.0f; }
static void make_steps(void) {
    int n, i, k;
    for (n = 0; n < KINDS; n++) {
        float *w = (float *)calloc(LONG, sizeof *w), lo = 0, body = 0, body2 = 0, hum = 0, peak = 1e-6f; float heel = 0.028f + 0.012f * chance(), toe = heel + 0.085f + 0.03f * chance();
        for (k = 0; k < 420; k++) {
            int first = chance() < 0.45f, at, len; float t = (first ? heel : toe) + (chance() + chance() + chance() - 1.5f) * (first ? 0.030f : 0.055f), f = 1500 + 4200 * chance() * chance(), a = (0.25f + chance() * chance()) * (first ? 0.8f : 1), ph = chance() * 6.28f, q = 0.00035f + 0.0016f * chance();
            at = (int)(t * 44100); len = (int)(q * 7 * 44100); if (at < 0) continue;
            for (i = 0; i < len && at + i < LONG; i++) { float s = i / 44100.0f; w[at + i] += a * expf(-s / q) * (0.55f * sinf(6.2832f * f * s + ph) + 0.75f * (chance() * 2 - 1)); }
        }
        for (i = 0; i < LONG; i++) {
            float t = i / 44100.0f, press_ = expf(-powf((t - heel) / 0.020f, 2)) + 0.75f * expf(-powf((t - toe) / 0.040f, 2)), x = w[i];
            hum += 0.030f * ((chance() * 2 - 1) - hum); body += 0.10f * (hum - body); body2 += 0.012f * (body - body2);
            lo += 0.62f * (x - lo); w[i] = lo * 0.55f + (body - body2) * press_ * 3.0f + 0.16f * press_ * (chance() * 2 - 1) * 0.6f;
            if (i > LONG - 2000) w[i] *= (LONG - i) / 2000.0f;
            if (fabsf(w[i]) > peak) peak = fabsf(w[i]);
        }
        for (i = 0; i < LONG; i++) w[i] = tanhf(w[i] / peak * 2.2f);
        SDL_MemoryBarrierRelease(); crisp[n] = w;
    }
}
/* Sand gives way: a soft thud of the heel, then grains that slide and trickle. No crackle. */
static void make_shuffles(void) {
    int n, i;
    for (n = 0; n < KINDS; n++) {
        float *w = (float *)calloc(LONG, sizeof *w), a = 0, b = 0, c = 0, d = 0, thud = 0, th2 = 0, peak = 1e-6f, heel = 0.030f + 0.010f * chance(), toe = heel + 0.100f + 0.030f * chance(), grit = 0;
        for (i = 0; i < LONG; i++) {
            float t = i / 44100.0f, x = chance() * 2 - 1, e1 = expf(-powf((t - heel) / 0.022f, 2)), s = t - toe, e2 = (s < 0 ? expf(-powf(s / 0.045f, 2)) : expf(-s / 0.060f)), tone = 0.34f - 0.12f * (t < toe ? 0 : fminf(s * 6, 1));
            a += tone * (x - a); b += tone * (a - b); c += 0.055f * (b - c); d += 0.055f * (c - d);          /* between about 400 and 3000 Hz, darker as it trickles out */
            thud += 0.012f * (x - thud); th2 += 0.012f * (thud - th2);
            grit = grit * 0.90f + (chance() < 0.030f ? (chance() * 2 - 1) * chance() : 0);
            w[i] = (b - d) * (0.55f * e1 + 0.95f * e2) + th2 * 3.0f * e1 + 0.10f * grit * (e1 * 0.4f + e2);
            if (i > LONG - 2000) w[i] *= (LONG - i) / 2000.0f;
            if (fabsf(w[i]) > peak) peak = fabsf(w[i]);
        }
        for (i = 0; i < LONG; i++) w[i] = tanhf(w[i] / peak * 1.5f);
        SDL_MemoryBarrierRelease(); shuffle[n] = w;
    }
}
static void step_(int run, int sandy, float loud) {
    static int last; int i, best = 0, n; float **set = sandy ? shuffle : crisp;
    if (sandy ? !shuffle[KINDS - 1] : !crisp[KINDS - 1]) { if (sandy) make_shuffles(); else make_steps(); }
    do n = (int)(chance() * (KINDS - 0.01f)); while (n == last);
    last = n;
    for (i = 0; i < 8; i++) { if (!foot[i].w) { best = i; break; } if (foot[i].at > foot[best].at) best = i; }
    foot[best].at = 0; foot[best].vol = loud * (0.80f + 0.30f * chance()) * (run ? 1.2f : 1) * (sandy ? 1900 : 3000); foot[best].w = set[n];
}
static void crunch(float run, int sandy) { hear_crunch(sandy, run > 30); step_(run > 30, sandy, 1); }
void snow_his(int sandy, int run) { step_(run, sandy, 0.8f); }      /* the other player */
void snow_sound(s16 *pcm, int frames) {
    int i, k; hero_step();
    for (k = 0; k < 8; k++) if (foot[k].w) for (i = 0; i < frames; i++) {
        int c, s; if (foot[k].at >= LONG) { foot[k].w = 0; break; }
        s = (int)(foot[k].w[foot[k].at++] * foot[k].vol);
        for (c = 0; c < 2; c++) { int q = pcm[i * 2 + c] + s; pcm[i * 2 + c] = (s16)(q > 32767 ? 32767 : q < -32768 ? -32768 : q); }
    }
}
