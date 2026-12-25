/* hearth.h, part of rooms.c: the open fires. Behind the opening of each fireplace stands a real one, as deep as the
 * opening: logs on a bed of embers, flames that climb around them and tear off, a few sparks. Every point of the
 * picture that looks through the opening walks through it. Two of the openings are only painted on the wall: there the
 * fire stands behind the painting, where that is dark. In winter the game had a painted fire of its own in two of them,
 * it stays out while ours burns. */
typedef struct { int map; float at[3], side[2], half, high, deep; int open; } hearth_t;      /* the foot of the opening, in the middle; along the wall; open: one can really look in */
static const hearth_t HEARTH[] = {
    {  88, { -1060, 0,  -280 }, NORTH, 134, 192, 125, 0 },
    { 128, {  -920, 0, -1060 }, WEST,  340, 480, 280, 1 },
    { 136, { -1060, 0,   520 }, NORTH, 340, 480, 280, 1 },
    { 192, { -1720, 0, -1300 }, WEST,  172, 196, 140, 0 },
};
static GLuint hprog, t_mist; static hides_t painted; static u32 painted_tmd; static int painted_map;
static const hearth_t *hearth_here(void) { int i; for (i = 0; i < (int)(sizeof HEARTH / sizeof *HEARTH); i++) if (HEARTH[i].map == house()) return &HEARTH[i]; return 0; }

static const char *HFS =
"#version 450 core\n"
"layout(binding=1) uniform sampler2D u_depth; layout(binding=4) uniform sampler2D u_color; layout(binding=5) uniform sampler3D u_mist; out vec4 o;\n"
"uniform mat3 u_back; uniform vec3 u_t, u_p, u_at; uniform vec2 u_side, u_org; uniform vec4 u_box; uniform float u_s, u_time, u_open, u_fire, u_calm;\n"      /* box: half, high, deep, unit */
"vec4 mist(vec3 p) { vec3 i = floor(p), f = p - i; return textureLod(u_mist, (i + f * f * (3.0 - 2.0 * f) + 0.5) / 32.0, 0.0); }\n"
/* everything below is measured as if the opening were 680 wide */
"vec3 bend(vec3 p, float t) { float h = clamp((p.y - 10.0) / 190.0, 0.0, 1.25); vec3 a = mist(vec3(p.x * 0.0034, p.y * 0.0021 - t * 0.75, p.z * 0.0034 + t * 0.05)).xyz - 0.5, b = mist(vec3(p.x * 0.0085, p.y * 0.0060 - t * 1.95, p.z * 0.0085)).xyz - 0.5; p.x += (a.x * 150.0 + b.x * 74.0) * h; p.z += (a.z * 70.0 + b.z * 40.0) * h; vec3 c = mist(vec3(p.x * 0.021, p.y * 0.0125 - t * 3.9, p.z * 0.021)).xyz - 0.5; p.xz += c.xz * 30.0 * h; return p; }\n"
"float flame(vec3 p, float t, out float h) {\n"
"  h = 0.0; if (p.y < 14.0 || p.y > 420.0) return 0.0; vec3 q = bend(p, t);\n"
"  float up = q.x * 0.0062, lick = mist(vec3(up, t * 0.55, q.z * 0.003)).x * 0.65 + mist(vec3(up * 2.7 + 0.4, t * 1.30, 0.3)).y * 0.35, side = q.x / 225.0;\n"
"  float top = (150.0 + 430.0 * smoothstep(0.28, 0.74, lick)) * (1.0 - 0.72 * side * side) * mix(0.35, 1.0, u_fire); if (top < 20.0) return 0.0; h = (p.y - 14.0) / top;\n"
"  float wide = 98.0 * (1.0 - 0.66 * h), across = (q.z - 138.0) / max(wide, 4.0), slab = 1.0 - across * across, tip = 1.0 - h, edge = 1.0 - smoothstep(0.72, 1.0, abs(side));\n"
"  float curl = mist(vec3(q.x * 0.0125, q.y * 0.0072 - t * 2.4, q.z * 0.0125)).z; return smoothstep(0.10, 0.85, min(slab, tip * 1.35) * 1.45 + (curl - 0.58) * (1.05 + 1.7 * h)) * edge;\n"
"}\n"
"float rod(vec3 p, vec3 a, vec3 b, float r) { vec3 d = b - a, q = p - a; float k = clamp(dot(q, d) / dot(d, d), 0.0, 1.0); return length(q - d * k) - r; }\n"
"float wood(vec3 p, out float which) { float a = rod(p, vec3(-182, 44, 188), vec3(170, 50, 176), 38.0), b = rod(p, vec3(-150, 40, 92), vec3(158, 36, 108), 34.0), c = rod(p, vec3(-104, 98, 84), vec3(62, 118, 196), 29.0), d = rod(p, vec3(118, 92, 78), vec3(-6, 128, 190), 23.0), m = min(min(a, b), min(c, d)); which = m == a ? 0.0 : m == b ? 1.0 : m == c ? 2.0 : 3.0; return m; }\n"
"float solid(vec3 p, out float which) { float k = wood(p, which), g = mist(p * vec3(0.022, 0.034, 0.034)).x, f = mist(p * vec3(0.045, 0.11, 0.11) + 0.3).y; k += (g - 0.5) * 13.0 + (f - 0.5) * 8.0;\n"
"  vec2 e = vec2(p.x / 235.0, (p.z - 140.0) / 118.0); float bed = p.y - (30.0 * max(0.0, 1.0 - dot(e, e)) + (g - 0.5) * 12.0 * step(dot(e, e), 1.2) + (f - 0.5) * 9.0 - 6.0); if (bed * 0.7 < k) { which = 9.0; return bed * 0.7; } return k; }\n"
"void main() {\n"
"  ivec2 px = ivec2(gl_FragCoord.xy); float z = texelFetch(u_depth, px, 0).r; if (z <= 0.0) discard; z = 4.0 / z;\n"
"  vec2 s = (vec2(px) + 0.5) / u_s - u_p.xy; vec3 w = u_back * (vec3(s * z / u_p.z, z) - u_t), eye = -(u_back * u_t), to = w - eye, along = vec3(u_side.x, 0.0, u_side.y), in_ = vec3(u_side.y, 0.0, -u_side.x);\n"
"  float a0 = dot(u_at - eye, in_) / dot(to, in_); if (a0 <= 0.0 || a0 > 1.0 + 6.0 / length(to)) discard;\n"       /* something stands in front of the opening */
"  vec3 e = eye + to * a0 - u_at, d = normalize(to); float k = u_box.w; vec3 p = vec3(dot(e, along), -e.y, 0.0) / k, r = vec3(dot(d, along), -d.y, dot(d, in_));\n"
"  vec3 mid = u_at - eye; float shift = dot(mid, along) / dot(mid, in_) * 138.0; if (u_open > 0.5) shift = dot(mid, along) / dot(mid, in_) * 45.0;\n"
"  if (abs(p.x) > u_box.x / k || p.y < 0.0 || p.y > u_box.y / k) discard;\n"
"  vec3 was = texelFetch(u_color, px - ivec2(u_org), 0).rgb; float dark = u_open > 0.5 ? 1.0 : 1.0 - smoothstep(0.13, 0.30, dot(was, vec3(0.3, 0.59, 0.11)));\n"
"  p.x -= shift; float deep = u_box.z / k, end = deep / max(r.z, 0.05); if (r.y < 0.0) end = min(end, p.y / -r.y + 8.0); if (u_open > 0.5) end = min(end, length(to) * (1.0 - a0) / k + 6.0);\n"
"  float t = u_time, turn = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))), far = 2.0, which = 0.0, hit = 0.0;\n"
"  for (int i = 0; i < 56 && far < end; i++) { float g = solid(p + r * far, which); if (g < 0.7) { hit = 1.0; break; } far += g * 0.6; } far = min(far, end);\n"
"  vec3 c = vec3(0.0); float cover = 0.0, throb = 0.88 + 0.12 * sin(t * 5.3) * sin(t * 3.1 + 1.0);\n"
"  if (hit > 0.5) { vec3 q = p + r * far; float u; vec2 h = vec2(2.2, 0.0); float g = solid(q, u); vec3 n = normalize(vec3(solid(q + h.xyy, u), solid(q + h.yxy, u), solid(q + h.yyx, u)) - g);\n"
"    float a = mist(q * vec3(0.024, 0.060, 0.060)).x, b = mist(q * vec3(0.055, 0.14, 0.14) + 0.2).y, slow = mist(vec3(q.x * 0.006, t * 0.07, q.z * 0.006)).z;\n"
"    float up = clamp(-n.y, 0.0, 1.0), near = exp(-max(q.y - 14.0, 0.0) / 46.0);\n"
"    vec3 lit = vec3(1.0, 0.46, 0.14) * (0.30 + 0.70 * max(dot(n, normalize(vec3(0.0, 0.75, 0.25))), 0.0)) * throb * u_fire;\n"
"    if (which > 8.0) { float heat = clamp(1.25 * a + 0.75 * b - 0.62 + 0.55 * (slow - 0.5), 0.0, 1.0) * (1.0 - smoothstep(0.55, 1.15, length(vec2(q.x / 235.0, (q.z - 140.0) / 118.0)))); c = vec3(0.10, 0.085, 0.075) * lit + mix(vec3(0.55, 0.07, 0.01), vec3(1.0, 0.52, 0.12), heat) * smoothstep(0.08, 0.55, heat) * (0.45 + 0.55 * u_fire); cover = smoothstep(1.25, 0.95, length(vec2(q.x / 235.0, (q.z - 140.0) / 118.0))); }\n"
"    else { vec3 bark = mix(vec3(0.13, 0.075, 0.045), vec3(0.34, 0.21, 0.12), a) * (0.55 + 0.75 * b); float crack = smoothstep(0.42, 0.22, a) * smoothstep(0.62, 0.35, b), heat = (0.75 * near + 0.75 * up + 0.35 * (slow - 0.35)); bark = mix(bark, vec3(0.05, 0.045, 0.045), clamp(heat, 0.0, 0.85)); c = bark * lit * 1.5 + vec3(1.0, 0.33, 0.06) * crack * clamp(heat + 0.15, 0.0, 1.0) * (0.4 + 0.6 * u_fire) * throb; cover = 1.0; }\n"
"    c *= clamp(u_fire * 1.6, 0.0, 1.0); cover *= clamp(u_fire * 3.0, 0.0, 1.0); }\n"
/* the flames: thin and see-through at the rim, bright inside */
"  float step_ = far / 30.0, glow = 0.0, hot = 0.0; if (u_fire > 0.0) for (int i = 0; i < 30; i++) { float h, g = flame(p + r * step_ * (float(i) + turn), t, h); if (g > 0.0) { g *= step_ / 52.0; glow += g; hot += g * clamp(1.15 - h, 0.0, 1.0); } }\n"
"  hot /= max(glow, 1e-4); glow *= smoothstep(0.0, 0.3, u_fire); float thick = 1.0 - exp(-glow * 1.35);\n"
"  vec3 tint = mix(vec3(0.80, 0.13, 0.015), vec3(1.0, 0.44, 0.06), smoothstep(0.05, 0.50, thick)); tint = mix(tint, vec3(1.0, 0.80, 0.34), smoothstep(0.42, 0.88, thick) * smoothstep(0.10, 0.75, hot)); tint = mix(tint, vec3(1.0, 0.95, 0.72), smoothstep(0.80, 0.99, thick) * smoothstep(0.55, 0.95, hot) * 0.55);\n"
"  vec3 fire = tint * thick * 1.05; float veil = thick * 0.97;\n"
/* sparks: each climbs once in a while, sways, and goes out */
"  vec3 spark = vec3(0.0); for (int i = 0; i < 7; i++) { float f = float(i), life = t * (0.42 + 0.06 * f) + f * 0.37, n = floor(life), a = life - n; vec3 q = fract(sin(vec3(n * 12.9 + f * 78.2, n * 39.3 + f * 11.1, n * 73.1 + f * 27.7)) * 43758.5453); if (q.z > 0.55) continue;\n"
"    vec3 m = vec3((q.x - 0.5) * 260.0 + 26.0 * sin(a * 7.0 + f) * a, 70.0 + 390.0 * a * (0.6 + 0.4 * q.y), 70.0 + 130.0 * q.y) - p; float l = dot(m, r); if (l > far) continue; float g = length(m - r * l); spark += vec3(1.0, 0.55, 0.16) * smoothstep(4.6, 1.2, g) * (1.0 - a) * (1.0 - a) * 1.6; }\n"
"  spark *= u_fire;\n"
/* the bricks around it shine */
"  vec3 q = p + r * far; float shine = 1.0 / (1.0 + dot(q - vec3(0, 120, 130), q - vec3(0, 120, 130)) / 26000.0); vec3 bricks = u_open > 0.5 ? was * vec3(1.55, 0.62, 0.17) * shine * throb * u_fire * 1.1 : vec3(0.30, 0.085, 0.018) * shine * u_fire * throb;\n"
"  c = c * cover + bricks * (1.0 - cover); cover = max(cover, u_calm); c = c * (1.0 - veil) + fire + spark; cover = 1.0 - (1.0 - cover) * (1.0 - veil);\n"
"  vec3 over = max(c - 0.86, 0.0); c = min(c, 0.86) + 0.14 * (1.0 - exp(-over / 0.30)); o = vec4(c, cover) * dark;\n"
"}\n";

static void hearth_area(u32 tmd) {        /* the game's own painted fire */
    static const u8 F[8][4] = { { 3, 0, 8, 16 }, { 3, 4, 20, 28 }, { 4, 0, 8, 16 }, { 4, 4, 24, 32 }, { 3, 0, 16, 24 }, { 3, 4, 28, 36 }, { 4, 0, 20, 28 }, { 4, 4, 36, 44 } };
    const hearth_t *q = hearth_here(); u32 base = tmd + 12; int nobj = (int)RD32(tmd + 8), o, i, k; painted.n = 0; painted_tmd = tmd; painted_map = (int)RD32(AREA_MAP);
    if (!q || !q->open || nobj <= 0 || nobj > 2000) return;
    for (o = 0; o < nobj; o++) {
        u32 ob = base + (u32)o * 28, vt = base + RD32(ob), p = base + RD32(ob + 16); int np = (int)RD32(ob + 20), n = (int)RD32(ob + 4);
        for (i = 0; i < np && i < 20000; i++) {
            u32 mode = RD8(p + 3); const u8 *f = F[(mode >> 2 & 1) | (mode >> 3 & 1) << 1 | (mode >> 4 & 1) << 2]; int in = 1;
            if ((mode & 0xE0) != 0x20) break;
            if ((mode & 6) == 6) {
                for (k = 0; k < f[0]; k++) { int vi = RD16(p + f[2] + (u32)k * 2); u32 a = vt + (u32)(vi < n ? vi : 0) * 8; float e[3] = { (s16)RD16(a) - q->at[0], (s16)RD16(a + 2), (s16)RD16(a + 4) - q->at[2] }, s = e[0] * q->side[0] + e[2] * q->side[1], d = e[0] * q->side[1] - e[2] * q->side[0]; if (fabsf(s) > q->half + 6 || e[1] > 6 || e[1] < -q->high - 6 || d < -6 || d > q->deep + 6) in = 0; }
                if (in) hides_add(&painted, ob, p, f[2], f[0]);
            }
            p += f[3];
        }
    }
    rt_log("hearth: map %d, %d painted fires out\n", painted_map, painted.n);
}
static float hearth_burns(void) { return painted.n && painted_map == (int)RD32(AREA_MAP) ? 1.0f : burning; }      /* where the game's fire burnt all day, ours does */
void hearth_object(u32 ob, int back) { hides_object(&painted, ob, back, painted.n && painted_map == (int)RD32(AREA_MAP) && rooms_ready()); }

static int hearth_init(void) {
    static int done; static u8 dots[32 * 32 * 32 * 4]; u32 s = 0x2F6E2B1; int i; if (done) return done > 0; done = -1;
    if (!(hprog = glr_program(VS, HFS, "a fire"))) return 0;
    for (i = 0; i < (int)sizeof dots; i++) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; dots[i] = (u8)(s >> 11); }
    gl.GenTextures(1, &t_mist); gl.BindTexture(GL_TEXTURE_3D, t_mist); gl.TexStorage3D(GL_TEXTURE_3D, 1, GL_RGBA8, 32, 32, 32); gl.TexSubImage3D(GL_TEXTURE_3D, 0, 0, 0, 0, 32, 32, 32, GL_RGBA, GL_UNSIGNED_BYTE, dots);
    gl.TexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_REPEAT); gl.TexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_REPEAT); gl.TexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_REPEAT);
    done = 1; return 1;
}
static void hearth_draw(const view_t *v, int x, int y, int w, int h) {        /* after the light, while the pictures it needs are still in their places */
    const hearth_t *q = hearth_here(); float lo[2] = { 1e9f, 1e9f }, hi[2] = { -1e9f, -1e9f }, on = hearth_burns(); int i, k, r[4];
    if (!q || on <= 0.003f || !hearth_init()) return;
    for (i = 0; i < 4; i++) { float p[3] = { q->at[0] + q->side[0] * q->half * (i & 1 ? 1 : -1), i & 2 ? -q->high : 0, q->at[2] + q->side[1] * q->half * (i & 1 ? 1 : -1) }, c[3], a[2]; for (k = 0; k < 3; k++) c[k] = v->m[k * 3] * p[0] + v->m[k * 3 + 1] * p[1] + v->m[k * 3 + 2] * p[2] + v->t[k]; if (c[2] < 50) return; a[0] = (v->ox + c[0] * v->h / c[2]) * v->s; a[1] = (v->oy + c[1] * v->h / c[2]) * v->s; for (k = 0; k < 2; k++) { lo[k] = fminf(lo[k], a[k]); hi[k] = fmaxf(hi[k], a[k]); } }
    r[0] = (int)fmaxf(lo[0] - 2, (float)x); r[1] = (int)fmaxf(lo[1] - 2, (float)y); r[2] = (int)fminf(hi[0] + 3, (float)(x + w)); r[3] = (int)fminf(hi[1] + 3, (float)(y + h)); if (r[2] <= r[0] || r[3] <= r[1]) return;
    gl.UseProgram(hprog); gl.ActiveTexture(GL_TEXTURE5); gl.BindTexture(GL_TEXTURE_3D, t_mist); gl.ActiveTexture(GL_TEXTURE0); gl.Enable(GL_SCISSOR_TEST); gl.Scissor(r[0], r[1], r[2] - r[0], r[3] - r[1]);
#define V(name) gl.GetUniformLocation(hprog, name)
    gl.UniformMatrix3fv(V("u_back"), 1, 0, v->back); gl.Uniform3f(V("u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(V("u_p"), v->ox, v->oy, v->h); gl.Uniform1f(V("u_s"), (float)v->s); gl.Uniform3f(V("u_at"), q->at[0], q->at[1], q->at[2]); gl.Uniform2f(V("u_side"), q->side[0], q->side[1]); gl.Uniform2f(V("u_org"), (float)x, (float)y);
    gl.Uniform4f(V("u_box"), q->half, q->high, q->deep, q->half / 340.0f); gl.Uniform1f(V("u_open"), (float)q->open); gl.Uniform1f(V("u_fire"), on); gl.Uniform1f(V("u_calm"), painted.n && painted_map == (int)RD32(AREA_MAP) ? 0.60f : 0); gl.Uniform1f(V("u_time"), (vblank_count % 216000) / 60.0f);
#undef V
    gl.Enable(GL_BLEND); gl.BlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE); gl.BindVertexArray(vao); gl.DrawArrays(GL_TRIANGLES, 0, 3); gl.Disable(GL_BLEND); gl.Disable(GL_SCISSOR_TEST);
}
