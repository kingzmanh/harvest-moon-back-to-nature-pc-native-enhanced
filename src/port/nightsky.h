/* nightsky.h (part of water.c): stars and the moon, mirrored in the water. The game
 * takes light away from the finished picture when it gets dark, so they are laid on the
 * water after that. The water is drawn once more with the same waves, only where nothing
 * stands in front of it; what rises from the banks hides the sky behind it. */
static GLuint nprog[4], n_dep, nfbo, nvao, ndark; static int nw, nh, n_due, n_bad, n_see[3], n_mirror; static view_t n_view; static float n_stars, n_moon, n_moonat[3][2], n_mid[2];

static const char *NFS =
"layout(binding=14) uniform sampler2D u_veil; uniform float u_veiled; uniform vec4 u_sky, u_moonat; uniform vec2 u_mid; uniform vec3 u_calm;\n"        /* u_sky: stars, moon, how full, haze; u_moonat: where its mirror image lies, night's progress; u_calm: how still, how far a wave throws it, size of a dot */
SHOOT_GLSL
"vec2 flat2(vec2 e) { return vec2(dot(e, vec2(0.70711, 0.70711)), dot(e, vec2(-0.70711, 0.70711)) * 0.448); }\n"        /* as wide and as high as it looks from up here */
"void main() {\n"
"  ivec2 px = ivec2(gl_FragCoord.xy - u_org.xy); vec3 v = u_r * f_w + u_t; float zs = away(px); if (zs < v.z - 16.0) discard;\n"
"  vec3 s = stream(f_w.xz), eye = -inverse(u_r) * u_t, V = normalize(f_w - eye); vec4 k = at(f_w.x); vec2 dir = normalize(vec2(1.0, k.w));\n"
"  vec3 g = waves(s, f_w.xz); vec2 slope = (g.x * dir + g.y * vec2(-dir.y, dir.x)) * 0.045;\n"
"  for (int i = 0; i < 4; i++) { vec2 e = f_w.xz - u_rise[i].xy; float d = length(e), a = u_rise[i].z, q = d - a * 95.0; if (u_rise[i].w > 0.0 && q > -75.0 && q < 25.0) slope += e / max(d, 1.0) * sin(q * 0.16) * smoothstep(-75.0, -20.0, q) * (1.0 - smoothstep(5.0, 25.0, q)) * u_rise[i].w * 0.30 * max(1.0 - a / 2.6, 0.0); }\n"
"#ifdef SEA\n"
"  float shore = smoothstep(20.0, 160.0, film(f_w.xz));\n"
"#else\n"
"  float shore = smoothstep(6.0, 46.0, s.z) * (1.0 - smoothstep(-8.0, 0.0, ice_at(f_w.xz, s.z)));\n"
"#endif\n"
"  if (shore <= 0.0) discard;\n"
/* what stands on the banks is mirrored there, not the sky */
"  vec3 M = normalize(reflect(V, vec3(0.0, -1.0, 0.0)) + vec3(slope.x, 0.0, slope.y)), vm = u_r * M; float t = 14.0, open = 1.0;\n"
"  for (int i = 0; i < 40; i++) { t *= 1.106; vec3 q = v + vm * t; vec2 e = (u_p.xy + q.xy * u_p.z / q.z) * u_org.z - u_org.xy; if (any(lessThan(e, vec2(1.0))) || any(greaterThan(e, vec2(textureSize(u_depth, 0)) - 2.0))) break;\n"
"    float z = away(ivec2(e)); if (z < q.z && q.z - z < 60.0 + t * 0.35) { open = smoothstep(500.0, 780.0, t); break; } }\n"
"#ifndef POND\n"          /* the river is narrow and its banks are high: only what is close hides the sky there */
"  open = max(open, 0.90 * smoothstep(90.0, 260.0, t));\n"
"#endif\n"
"  if (open <= 0.0) discard;\n"
"  vec2 bend = flat2(slope) * vec2(1.0, 1.9) * u_calm.y; vec3 c = vec3(0.010, 0.016, 0.040) * u_sky.x; float cover = 0.42 * max(u_sky.x, u_sky.y * 0.8), dot_ = u_calm.z, clock = u_day.z;\n"
/* the stars: one here and there, few bright ones, some a little blue or gold */
"  if (u_sky.x > 0.0) {\n"
"    vec2 p = flat2(f_w.xz - u_mid * 0.25) + bend * vec2(0.50, 0.34) + vec2(u_moonat.w * 240.0, 0.0), q = p / 165.0; ivec2 n0 = ivec2(floor(q));\n"
"    for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {\n"
"      ivec2 n = n0 + ivec2(i, j); vec4 a = h4(n, 901u), b = h4(n, 977u); if (b.x > 0.52) continue;\n"
"      vec2 e = (q - vec2(n) - 0.08 - 0.84 * a.xy) * 165.0; float big = pow(a.z, 5.0), r = max(6.0 + 6.5 * big, dot_ * 1.1), d2 = dot(e, e);\n"
"      float wink = 0.72 + 0.28 * sin(clock * (1.1 + 1.9 * a.w) + b.y * 40.0) * sin(clock * 0.7 + b.z * 30.0), power = (0.40 + 1.15 * big + 0.30 * a.z) * wink;\n"
"      vec3 tone = b.w < 0.22 ? vec3(1.0, 0.86, 0.66) : b.w > 0.62 ? vec3(0.72, 0.84, 1.0) : vec3(0.93, 0.96, 1.0);\n"
"      c += tone * power * (exp(-d2 / (r * r)) + 0.20 * big * exp(-d2 / (r * r * 14.0)));\n"
"    }\n"
"    c *= u_sky.x * mix(0.55, 1.0, u_calm.x) * (0.80 + 0.35 * clamp(g.z, -1.0, 1.0));\n"
"  }\n"
/* the moon: as full as that night's is bright; the waves break it, and it draws a path of glints */
"  if (u_sky.y > 0.0) {\n"
"    vec2 e = flat2(f_w.xz - u_moonat.xy), m = e + bend * vec2(1.0, 1.25); float R = 92.0, r = length(m), rim = smoothstep(R + dot_, R - dot_, r);\n"
"    vec2 u = m / R; float edge = sqrt(max(1.0 - u.y * u.y, 0.0)) * (1.0 - 2.0 * u_sky.z), lit = smoothstep(-0.06, 0.10, u.x - edge * 1.0), seas = texture(u_noise, u * 0.16 + 0.37).z * 0.6 + texture(u_noise, u * 0.33 + 0.11).z * 0.4;\n"
"    vec3 face = vec3(0.98, 0.96, 0.89) * (0.96 - 0.32 * smoothstep(-0.2, 0.7, seas)) * (1.0 - 0.14 * dot(u, u));\n"
"    float glow = exp(-r / 105.0) * 0.20 + exp(-r / 360.0) * 0.085;\n"
"    vec2 f = f_w.xz; float w1 = texture(u_noise, f / vec2(210.0, 250.0) + vec2(clock * 0.09, -clock * 0.05)).z, w2 = texture(u_noise, f.yx / vec2(330.0, 270.0) + vec2(-clock * 0.05, clock * 0.07)).z;\n"
"    float wide = 34.0 + 0.26 * abs(e.y), path = exp(-e.x * e.x / (wide * wide)) * exp(-abs(e.y) / 520.0) * smoothstep(0.62, 1.25, w1 * 0.8 + w2 * 0.8 + 0.25 * g.z) * mix(0.95, 0.42, u_calm.x);\n"
"    cover = mix(cover, 1.0, rim * lit * u_sky.y); c = c * (1.0 - rim) + (face * rim * mix(0.05, 1.0, lit) + vec3(0.62, 0.76, 1.0) * glow + vec3(0.90, 0.94, 1.0) * path * (1.0 - rim)) * u_sky.y;\n"
"  }\n"
"#ifdef LAKE\n"
"  shore *= 1.0 - 0.9 * clamp(foam_at() * 1.3, 0.0, 1.0);\n"          /* foam mirrors nothing */
"#endif\n"
"  if (u_veiled > 0.5) { float a = texelFetch(u_veil, px, 0).a; shore *= (1.0 - a) * (1.0 - a); }\n"          /* the steam of the hot spring lies over it */
"  c += falling(flat2(f_w.xz) + bend * vec2(0.50, 0.34), dot_) * mix(0.70, 1.0, u_calm.x) * (0.85 + 0.30 * clamp(g.z, -1.0, 1.0));\n"      /* shooting.c */
"  shore *= open * (1.0 - 0.75 * u_sky.w); c *= shore; cover *= shore;\n"
"  o = vec4(c + (fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) - 0.5) / 255.0, cover);\n"
"}\n";

static float nsmooth(float a, float b, float x) { x = (x - a) / (b - a); x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }
static float night_minute(void) { float t = (float)((s16)RD16(0x80070CF8u) * 60 + (s16)RD16(0x80070CFAu)); return t < 720 ? t + 1440 : t; }
int nightsky_ready(void) { float t; if (!gpu_gl || !port_nightsky || !port_water || !outdoors() || RD16(WEATHER)) return 0; t = night_minute(); return t > 1110 && t < 1770 && water_ready(); }
void nightsky_begin(void) { n_due = 0; }

static int nightsky_init(void) {
    static const char *top[4] = { "#version 450 core\n", "#version 450 core\n#define POND\n", "#version 450 core\n#define POND\n#define LAKE\n", "#version 450 core\n#define POND\n#define LAKE\n#define SEA\n" };
    static const char *DV = "#version 450 core\nvoid main() { gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.5, 1.0); }\n", *DF = "#version 450 core\nuniform vec3 u_take; out vec4 o; void main() { o = vec4(u_take, 0.0); }\n";
    const char *end = strstr(FS, "void main() {"); int i; size_t n;
    if (n_bad) return 0;
    if (ndark) return 1;
    n_bad = 1; if (!end) return 0;
    n = (size_t)(end - FS);          /* the water's own waves, and another picture made of them */
    for (i = 0; i < 4; i++) {
        char *a = (char *)malloc(strlen(VS) + 128), *b = (char *)malloc(n + strlen(NFS) + 128); size_t l;
        strcat(strcpy(a, top[i]), VS); strcpy(b, top[i]); l = strlen(b); memcpy(b + l, FS, n); strcpy(b + l + n, NFS); nprog[i] = glr_program(a, b, "night sky"); free(a); free(b); if (!nprog[i]) return 0;
    }
    if (!(ndark = glr_program(DV, DF, "nightfall"))) return 0;
    gl.GenVertexArrays(1, &nvao); gl.GenFramebuffers(1, &nfbo); n_bad = 0; return 1;
}
/* where the moon's mirror image lies: near the middle of a lake, along a river, out on the sea; it comes along a little when he walks */
static void moon_lies(int which, float t) {
    static const float *was; static float mid[2]; float c[2], drift = ((t - 1080) / 660 - 0.5f) * 700, *at = n_moonat[which]; int i;
    if (which == 0) { c[0] = n_mid[0] + 850 + drift * 0.7f; water_across(c[0], 0.5f, &c[1]); at[0] = c[0]; at[1] = c[1]; return; }
    if (which == 1) { float best = -1; int j; c[0] = pool.x0 + pool.wide / 2; c[1] = pool.z0 + pool.long_ / 2; for (j = 0; j < POOL; j += 2) for (i = 0; i < POOL; i += 2) if (pool.map[j * POOL + i][0] > best) { best = pool.map[j * POOL + i][0]; c[0] = pool.x0 + (i + 0.5f) * pool.wide / POOL; c[1] = pool.z0 + (j + 0.5f) * pool.long_ / POOL; }
        drift *= fminf(best, 300) / 1500; at[0] = c[0] + drift * 0.7f; at[1] = c[1] + drift * 0.7f; return; }
    if (lake.sea || was != lake.map) {
        float best = -1e9f; int n = lake.w * lake.h; was = lake.map;
        for (i = 0; i < n; i += lake.sea ? 3 : 1) { float shore = lake.map[4 * i], x = lake.x0 + (i % lake.w) * lake.cell, z = lake.z0 + (i / lake.w) * lake.cell, good = lake.sea ? -fabsf(shore - 1300) - 0.5f * hypotf(x - n_mid[0], z - n_mid[1]) : shore; if (lake.foot[0][2] > 0) good -= 1.5f * fmaxf(0, 900 - hypotf(x - lake.foot[0][0], fmaxf(0, fabsf(z - lake.foot[0][1]) - lake.foot[0][3])));       /* not under the waterfall */
            if (good > best) { best = good; mid[0] = x; mid[1] = z; } }
    }
    if (lake.sea) { at[0] = mid[0] + drift * 0.5f; at[1] = mid[1] + drift * 0.5f; }
    else for (i = 0; i < 2; i++) at[i] = mid[i] + (n_mid[i] - mid[i]) * 0.12f + drift * 0.5f;
}
/* somewhere in the picture where there is water, for a shooting star; how much of the picture is water */
typedef struct { const view_t *v; float level; int which; } glimpse_t;
static float in_water(void *me, float out[2]) {
    glimpse_t *s = (glimpse_t *)me; const view_t *v = s->v; int n, i, hit = 0; float eye[3], d[3], q[3], k, x, z, a, b;
    for (i = 0; i < 3; i++) eye[i] = -(v->back[i] * v->t[0] + v->back[3 + i] * v->t[1] + v->back[6 + i] * v->t[2]);
    for (n = 0; n < 24; n++) {
        static u32 r = 77; r = r * 1664525u + 1013904223u; q[0] = (v->x1 + (v->x2 - v->x1) * ((r >> 8 & 0xFFF) / 4095.0f) - v->ox) / v->h; q[1] = (v->y1 + (v->y2 - v->y1) * ((r >> 20) / 4095.0f) - v->oy) / v->h; q[2] = 1;
        for (i = 0; i < 3; i++) d[i] = v->back[i] * q[0] + v->back[3 + i] * q[1] + v->back[6 + i] * q[2];
        if (d[1] < 0.02f) continue;
        k = (s->level - eye[1]) / d[1]; x = eye[0] + d[0] * k; z = eye[2] + d[2] * k;
        if (s->which == 0) { if (nway < 2 || x < x0 || x > x0 + nway * STEP) continue; water_across(x, 0.12f, &a); water_across(x, 0.88f, &b); if (z < fminf(a, b) || z > fmaxf(a, b)) continue; }
        else if (s->which == 1) { int j = (int)((z - pool.z0) / pool.long_ * POOL), c = (int)((x - pool.x0) / pool.wide * POOL); if (j < 0 || c < 0 || j >= POOL || c >= POOL || pool.map[j * POOL + c][0] < 40) continue; }
        else { int c = (int)((x - lake.x0) / lake.cell + 0.5f), j = (int)((z - lake.z0) / lake.cell + 0.5f); if (j < 0 || c < 0 || j >= lake.h || c >= lake.w || lake.map[4 * (j * lake.w + c)] < 80) continue; }
        { float near_ = 0; gl.ReadPixels((int)((q[0] * v->h + v->ox - v->x1) * v->s), (int)((q[1] * v->h + v->oy - v->y1) * v->s), 1, 1, GL_DEPTH_COMPONENT, GL_FLOAT, &near_); if (near_ > 4.0f / (k - 160)) continue; }       /* a bush stands before it */
        if (!hit++) { out[0] = (x + z) * 0.70711f; out[1] = (z - x) * 0.70711f * 0.448f; }
    }
    return hit / 24.0f;
}
/* the scene is drawn: what stands where is kept for later */
void nightsky_scene(const view_t *v, GLuint fbo, int w, int h) {
    float t = night_minute(), eye[3], f[3], y, k; int i;
    n_due = 0; n_moon = moon_shines(t >= 1440 ? t - 1440 : t, 0); n_stars = nsmooth(1135, 1215, t) * (1 - nsmooth(1690, 1750, t)) * (1 - 0.40f * n_moon);
    if (n_stars <= 0.01f && n_moon <= 0.01f) return;
    n_see[0] = on_farm() && nway > 1 && in_sight(v); n_see[1] = on_farm() && pool_in_sight(v); n_see[2] = !on_farm() && lake.on && lake_ready() && points_in_sight(v, lake.corner, lnv, 3, 18);
    if (getenv("HMBTN_SKYLOG") && vblank_count % 60 < 2) rt_log("night sky: river %.0f..%.0f, pond %.0f,%.0f + %.0f,%.0f, stars %.2f, moon %.2f at %.0f,%.0f %.0f,%.0f %.0f,%.0f, the picture's middle %.0f,%.0f\n", way[nway > 1 ? nway / 2 : 0][0], way[nway > 1 ? nway / 2 : 0][1], pool.x0, pool.z0, pool.wide, pool.long_, n_stars, n_moon, n_moonat[0][0], n_moonat[0][1], n_moonat[1][0], n_moonat[1][1], n_moonat[2][0], n_moonat[2][1], n_mid[0], n_mid[1]);
    if ((!n_see[0] && !n_see[1] && !n_see[2]) || !nightsky_init()) return;
    for (i = 0; i < 3; i++) { eye[i] = -(v->m[i] * v->t[0] + v->m[3 + i] * v->t[1] + v->m[6 + i] * v->t[2]); f[i] = v->m[6 + i]; }
    y = n_see[2] ? lake.level : level; k = f[1] > 0.05f ? (y - eye[1]) / f[1] : 10000; n_mid[0] = eye[0] + f[0] * k; n_mid[1] = eye[2] + f[2] * k;
    if (n_moon > 0.01f) for (i = 0; i < 3; i++) if (n_see[i]) moon_lies(i, t);
    if (w != nw || h != nh) {
        if (n_dep) gl.DeleteTextures(1, &n_dep);
        gl.GenTextures(1, &n_dep); gl.BindTexture(GL_TEXTURE_2D, n_dep); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH_COMPONENT32F, w, h); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl.BindFramebuffer(GL_FRAMEBUFFER, nfbo); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, n_dep, 0); nw = w; nh = h;
    }
    gl.Disable(GL_SCISSOR_TEST); gl.DepthMask(1); gl.BindFramebuffer(GL_READ_FRAMEBUFFER, fbo); gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, nfbo); gl.BlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    gl.BindFramebuffer(GL_FRAMEBUFFER, nfbo);
    if (shooting_ready()) { glimpse_t s = { v, y, n_see[2] ? 2 : n_see[1] ? 1 : 0 }; if (n_see[0] && n_see[1] && vblank_count / 2 % 2) { s.which = 0; } if (s.which < 2) s.level = s.which ? pool.level : level; shooting_step(1000, in_water, &s, s.which); }
    gl.BindFramebuffer(GL_FRAMEBUFFER, fbo); n_view = *v; n_due = 1;
}
/* the game darkens the picture for the night. dimmed: that is done already. 1: done here */
int nightsky_tint(u32 packet, int r, int g, int b, int dimmed) {
    static const float CALM[4][2] = { { 0.70f, 260 }, { 1, 300 }, { 1, 330 }, { 0.2f, 620 } };        /* river, pond, lake, sea */
    const view_t *v = &n_view; int x = v->x1 * v->s, y = v->y1 * v->s, i; float rise[4][4], full, t = night_minute();
    if (n_due == 2) return lights_is_tint(packet, r, g, b);
    if (!n_due || !lights_is_tint(packet, r, g, b)) return 0;
    n_due = 2; glr_flush(); fish_rises(rise); jump_rises(rise); full = n_moon <= 0 ? 0 : fminf(0.30f + 0.70f * (moon_full() - 0.40f) / 0.55f, 1);
    gl.Disable(GL_DEPTH_TEST); gl.DepthMask(0); gl.Enable(GL_BLEND); gl.BindFramebuffer(GL_FRAMEBUFFER, glr_shown_fbo()); gl.Enable(GL_SCISSOR_TEST); gl.Scissor(x, y, nw, nh);
    if (!dimmed) {
        gl.Viewport(x, y, nw, nh); gl.BlendEquationSeparate(GL_FUNC_REVERSE_SUBTRACT, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_ONE, GL_ONE, GL_ZERO, GL_ONE);
        gl.UseProgram(ndark); gl.Uniform3f(gl.GetUniformLocation(ndark, "u_take"), r / 255.0f, g / 255.0f, b / 255.0f); gl.BindVertexArray(nvao); gl.DrawArrays(GL_TRIANGLES, 0, 3);
    }
    gl.Viewport(0, 0, 1024 * v->s, 512 * v->s); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);        /* it covers the water's own blue a little */
    for (i = 0; i < 3; i++) if (n_see[i]) {
        int q = i == 2 && lake.sea ? 3 : i; GLuint p = nprog[q]; gl.UseProgram(p); wind_uniforms(p);
#define U(name) gl.GetUniformLocation(p, name)
        gl.UniformMatrix3fv(U("u_r"), 1, 1, v->m); gl.Uniform3f(U("u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(U("u_p"), v->ox, v->oy, v->h); gl.Uniform3f(U("u_org"), (float)x, (float)y, (float)v->s);
        gl.Uniform4f(U("u_way"), x0, 1 / (MOST * STEP), (i ? pool.level : level) - LIFT, MOST);
        if (i == 2) { gl.Uniform4f(U("u_pool"), lake.x0 - lake.cell / 2, lake.z0 - lake.cell / 2, lake.w * lake.cell, lake.h * lake.cell); gl.Uniform4fv(U("u_foot"), 1, lake.foot[0]); } else gl.Uniform4f(U("u_pool"), pool.x0, pool.z0, pool.wide, pool.long_);
        gl.Uniform4f(U("u_day"), 0, 0, (vblank_count % 1000000) / 60.0f, 11.6f / v->s); gl.Uniform4f(U("u_mood"), 0, (RD16(SEASON) & 3) == 3, 0, 0); gl.Uniform4fv(U("u_rise"), 4, rise[0]);
        gl.Uniform4f(U("u_sky"), n_stars, n_moon > 0 ? fminf(n_moon * 1.6f, 1) : 0, full, fog_now > 1 ? 1 : fog_now); gl.Uniform4f(U("u_moonat"), n_moonat[i][0], n_moonat[i][1], 0, (t - 1080) / 660); gl.Uniform2f(U("u_mid"), n_mid[0], n_mid[1]); gl.Uniform3f(U("u_calm"), CALM[q][0], CALM[q][1], 10.0f / v->s); { GLuint steam = hotspring_veil(); gl.Uniform1f(U("u_veiled"), steam ? 1.0f : 0.0f); if (steam) { gl.ActiveTexture(GL_TEXTURE14); gl.BindTexture(GL_TEXTURE_2D, steam); } }
#undef U
        shooting_uniforms(p, i, 0, 0); ice_uniforms(p);
        gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D, n_dep); gl.ActiveTexture(GL_TEXTURE5); gl.BindTexture(GL_TEXTURE_2D, i == 2 ? t_lake : i ? t_pool : t_way); gl.ActiveTexture(GL_TEXTURE10); gl.BindTexture(GL_TEXTURE_2D, t_noise); gl.ActiveTexture(GL_TEXTURE0);
        if (i == 2) { gl.BindVertexArray(lvao); gl.DrawArrays(GL_TRIANGLES, 0, lnv); } else { gl.BindVertexArray(vao); gl.DrawArrays(GL_TRIANGLE_STRIP, 0, i ? 4 : nway * 2); }
    }
    gl.Disable(GL_BLEND); gl.Disable(GL_SCISSOR_TEST); gl.DepthMask(1);
    return 1;
}
