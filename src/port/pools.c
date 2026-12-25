/* pools.c: puddles in the rain. They lie scattered over bare soil, sand and paving, small and large, in
 * uneven shapes that run together here and there; they mirror the trees, houses and people behind them and
 * the clouds, drops make rings in them, and so do the feet of whoever walks through. */
#include <math.h>
#include "rain.h"
#include "wind.h"
#include "storm.h"
#include "wet.h"
#include "ship.h"
#include "frost.h"

static GLuint prog, vao, cfbo, t_col, t_dep; static int cw, ch, bad;
static const char *VS = "#version 450 core\nvoid main() { gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.5, 1.0); }\n";
static const char *FS =
"#version 450 core\n"
"layout(binding=1) uniform sampler2D u_depth; layout(binding=2) uniform sampler2D u_color; layout(binding=5) uniform sampler2D u_height; layout(binding=6) uniform sampler2D u_kind; uniform vec4 u_map;\n" SHIP_GLSL
"uniform mat3 u_r, u_back; uniform vec3 u_t, u_p, u_org; uniform vec4 u_rain, u_step[8]; uniform float u_bright; uniform float u_much, u_flash, u_clear, u_ice; out vec4 o;\n"       /* u_rain: wind x, z, seconds, storm; u_step: place, seconds since, size */
POOL_GLSL
"float rings(vec2 p, float size, float rate) {\n"
"  float r = 0.0; vec2 q = p / size; ivec2 at = ivec2(floor(q));\n"
"  for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {\n"
"    ivec2 n = at + ivec2(i, j); vec4 a = cell(n, 0u); float t = u_rain.z * rate * (0.8 + 0.4 * a.x) + a.y * 50.0, turn = floor(t); t -= turn; vec4 b = cell(n, uint(turn) * 31337u + 5u);\n"
"    float d = length(q - vec2(n) - b.xy) - t * 0.95; if (b.z < 0.5) r += sin(clamp(d * 22.0, -6.283, 3.1416)) * smoothstep(-0.29, -0.05, d) * (1.0 - smoothstep(0.02, 0.15, d)) * (1.0 - t) * (1.0 - t);\n"
"  }\n"
"  return r;\n"
"}\n"
"float waves(vec2 p) {\n"
"  float r = u_clear > 0.5 ? 0.0 : rings(p, 104.0, 1.8) + 0.7 * rings(p + 37.0, 63.0, 2.3);\n"
"  for (int i = 0; i < 8; i++) if (u_step[i].z < 1.7) { float t = u_step[i].z, d = length(p - u_step[i].xy) - t * 165.0; r += 1.5 * u_step[i].w * sin(clamp(d * 0.17, -12.566, 3.1416)) * smoothstep(-74.0, -20.0, d) * (1.0 - smoothstep(4.0, 19.0, d)) * pow(1.0 - t / 1.7, 1.6); }\n"
"  return r;\n"
"}\n"
"void main() {\n"
"  ivec2 px = ivec2(gl_FragCoord.xy); float d = texelFetch(u_depth, px, 0).r; if (d <= 0.0) discard;\n"
"  vec2 s = (vec2(px) + 0.5 + u_org.xy) / u_org.z - u_p.xy; float z = 4.0 / d; vec3 view = vec3(s / u_p.z, 1.0), w = u_back * (view * z - u_t);\n"
"  if (aboard(w)) discard;\n"      /* no puddle stands on a ship that rocks */
"  vec2 uv = (w.xz - u_map.xy) * u_map.zw; if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) discard;\n"
"  float y = textureLod(u_height, uv, 0.0).r; if (abs(y - w.y) > 9.0) discard;\n"        /* only the ground itself: whatever stands on it hides the puddle */
"  float bare = smoothstep(0.72, 1.0, textureLod(u_kind, uv, 0.0).r); if (bare <= 0.0) discard;\n"
"  float f = full(w.xz) - (1.0 - bare) * 0.8 - u_much, wet = smoothstep(-0.26, 0.02, f), in_ = smoothstep(0.0, 0.05, f), deep = smoothstep(0.0, 0.40, f); if (wet <= 0.0) discard;\n"
"  vec3 c = texelFetch(u_color, px, 0).rgb, ground = c * mix(1.0, 0.70, wet);\n"          /* soaked soil around it */
"  if (in_ > 0.0) {\n"
"    float r = waves(w.xz) * (1.0 - u_ice); vec2 g = vec2(waves(w.xz + vec2(3.0, 0.0)) - r, waves(w.xz + vec2(0.0, 3.0)) - r) / 3.0 * (1.0 - u_ice);\n"
"    float gust = 0.010 * (1.0 + u_rain.w) * (1.0 - u_clear); g += gust * vec2(sin(dot(w.xz, vec2(0.071, 0.043)) - u_rain.z * 5.1), sin(dot(w.xz, vec2(-0.037, 0.083)) - u_rain.z * 4.3)) * smoothstep(0.1, 0.5, f);\n"
"    if (u_clear > 0.5) { vec2 a = w.xz / 41.0 + u_rain.xy * u_rain.z * 0.7; g += 0.010 * vec2(bump(a) - 0.5, bump(a.yx + 17.0) - 0.5); }\n"
"    vec3 V = normalize(u_back * view), n = normalize(vec3(-g.x * 1.6, -1.0, -g.y * 1.6)), R = reflect(V, n); R.y = min(R.y, -0.08); R = normalize(R);\n"
"    vec2 sky = w.xz + R.xz / -R.y * 2600.0 + u_rain.xy * u_rain.z * 60.0; float cloud = bump(sky / 1500.0) * 0.6 + bump(sky / 560.0) * 0.4;\n"
"    vec3 m = mix(vec3(0.28, 0.35, 0.43), vec3(0.76, 0.82, 0.87), smoothstep(0.22, 0.86, cloud)) * mix(1.0, 0.72, u_rain.w) + u_flash * 0.5;\n"
"    if (u_clear > 0.5) m = mix(mix(vec3(0.66, 0.78, 0.90), vec3(0.30, 0.50, 0.82), smoothstep(0.1, 0.9, -R.y)), vec3(0.96, 0.96, 0.95), 0.85 * smoothstep(0.52, 0.80, cloud)) * u_bright;\n"
/* what stands behind it, found by following the mirrored ray over the picture */
"    float noise = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))), run = 14.0 + 16.0 * noise, step_ = 34.0, was = 0.0; vec3 from = view * z, way = u_r * R; vec2 most = vec2(textureSize(u_color, 0));\n"
"    for (int i = 0; i < 34; i++) {\n"
"      vec3 q = from + way * run; vec2 at = (u_p.xy + q.xy * u_p.z / q.z) * u_org.z - u_org.xy; if (any(lessThan(at, vec2(1.0))) || any(greaterThan(at, most - 1.0))) break;\n"
"      float e = texelFetch(u_depth, ivec2(at), 0).r, there = e > 0.0 ? 4.0 / e : 1e6, miss = q.z - there;\n"
"      if (miss > 2.0 && miss < step_ * 1.4 + 26.0 + 60.0 * u_clear && (was <= 2.0 || u_clear < 0.5)) {\n"
"        float a = u_clear > 0.5 ? max(run - step_ / 1.055, 0.0) : run - step_, b = run; for (int k = 0; k < (u_clear > 0.5 ? 9 : 4); k++) { float mid = 0.5 * (a + b); q = from + way * mid; vec2 t2 = (u_p.xy + q.xy * u_p.z / q.z) * u_org.z - u_org.xy; float e2 = texelFetch(u_depth, ivec2(t2), 0).r; if (q.z > (e2 > 0.0 ? 4.0 / e2 : 1e6)) { b = mid; at = t2; } else a = mid; }\n"
"        if (u_clear > 0.5) { q = from + way * b; at = (u_p.xy + q.xy * u_p.z / q.z) * u_org.z - u_org.xy; float e2 = texelFetch(u_depth, ivec2(at), 0).r; if (e2 <= 0.0 || q.z - 4.0 / e2 > 30.0) { was = miss; run += step_; step_ *= 1.055; continue; } }\n"
"        vec3 hit = u_back * (q - u_t); if (w.y - hit.y < 7.0) { was = miss; run += step_; continue; }\n"        /* the ground beside it is no mirror picture */
"        vec2 rim = min(at, most - at) / most; m = mix(m, texelFetch(u_color, ivec2(at), 0).rgb * 0.92, smoothstep(0.0, 0.05, min(rim.x, rim.y))); break; }\n"
"      was = miss; run += step_; step_ *= 1.055;\n"
"    }\n"
"    float face = 1.0 - max(dot(-V, n), 0.0), mirror = clamp(mix(0.13, 0.62, sqrt(deep)) + 0.9 * face * face * face, 0.0, 0.86);\n"
"    vec3 mud = ground * mix(vec3(0.88, 0.85, 0.80), vec3(0.46, 0.44, 0.42), deep), water = mix(mud, m, mirror) + vec3(0.62, 0.70, 0.78) * (0.24 * clamp(r, 0.0, 1.2) - 0.09 * clamp(-r, 0.0, 1.0));\n"
"    float edge = smoothstep(0.0, 0.02, f) * (1.0 - smoothstep(0.02, 0.075, f)); water += vec3(0.62, 0.69, 0.76) * 0.07 * edge;\n"        /* the water's skin bends up at its edge */
/* a skin of ice: milky towards the rim, with cracks and trapped air */
"    if (u_ice > 0.0) { vec2 q = w.xz / 74.0, i = floor(q); float a1 = 9.0, a2 = 9.0; for (int y_ = -1; y_ <= 1; y_++) for (int x_ = -1; x_ <= 1; x_++) { vec4 a = cell(ivec2(i) + ivec2(x_, y_), 77u); float d_ = length(i + vec2(x_, y_) + a.xy - q); if (d_ < a1) { a2 = a1; a1 = d_; } else a2 = min(a2, d_); }\n"
"      float crack = (1.0 - smoothstep(0.012, 0.055, a2 - a1)) * smoothstep(0.35, 0.65, bump(w.xz / 160.0 + 3.0)), milk = 0.26 + 0.42 * (1.0 - smoothstep(0.02, 0.30, f)) + 0.22 * smoothstep(0.45, 0.75, bump(w.xz / 58.0) * 0.6 + bump(w.xz / 17.0) * 0.4); water = mix(water, vec3(0.86, 0.92, 0.97) * (0.55 + 0.45 * u_bright), clamp(milk + 0.35 * crack, 0.0, 0.85) * u_ice); }\n"
"    ground = mix(ground, water, in_);\n"
"  }\n"
"  o = vec4(ground, 1.0);\n"
"}\n";

/* where he put his feet lately */
static struct { float x, z; u32 at; } step_[8]; static int turn; static float lastx, lastz;
static void steps(void) {
    float x = (float)(s32)RD32(0x80071B00), z = (float)(s32)RD32(0x80071B08), d = hypotf(x - lastx, z - lastz);
    if (d > 600) { lastx = x; lastz = z; return; }
    if (d < 120) return;
    lastx = x; lastz = z; step_[turn].x = x; step_[turn].z = z; step_[turn].at = vblank_count; turn = (turn + 1) & 7;
}

void pools_draw(const view_t *v, GLuint fbo, int w, int h) {
    float at[8][4]; int i, storm = RD16(0x8007AD00u) == 3, clear = wet_ready();
    if (bad) return;
    if (!prog) { prog = glr_program(VS, FS, "puddles"); if (!prog) { bad = 1; return; } gl.GenVertexArrays(1, &vao); gl.GenFramebuffers(1, &cfbo); }
    if (w != cw || h != ch) {
        if (t_col) { gl.DeleteTextures(1, &t_col); gl.DeleteTextures(1, &t_dep); }
        gl.GenTextures(1, &t_col); gl.BindTexture(GL_TEXTURE_2D, t_col); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl.GenTextures(1, &t_dep); gl.BindTexture(GL_TEXTURE_2D, t_dep); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH_COMPONENT32F, w, h); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl.BindFramebuffer(GL_FRAMEBUFFER, cfbo); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t_col, 0); gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, t_dep, 0);
        cw = w; ch = h;
    }
    steps();
    for (i = 0; i < 8; i++) { at[i][0] = step_[i].x; at[i][1] = step_[i].z; at[i][2] = step_[i].at ? (vblank_count - step_[i].at) / 60.0f : 99; at[i][3] = 1; }
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, fbo); gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, cfbo); gl.Disable(GL_SCISSOR_TEST); gl.DepthMask(1); gl.BlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    gl.BindFramebuffer(GL_FRAMEBUFFER, fbo); gl.Viewport(0, 0, w, h); gl.UseProgram(prog); rain_kind(prog); rain_height(); ship_uniforms(prog);
    gl.UniformMatrix3fv(gl.GetUniformLocation(prog, "u_r"), 1, 1, v->m); gl.UniformMatrix3fv(gl.GetUniformLocation(prog, "u_back"), 1, 0, v->back);
    gl.Uniform3f(gl.GetUniformLocation(prog, "u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(gl.GetUniformLocation(prog, "u_p"), v->ox, v->oy, v->h); gl.Uniform3f(gl.GetUniformLocation(prog, "u_org"), v->x1 * v->s, v->y1 * v->s, v->s);
    gl.Uniform4f(gl.GetUniformLocation(prog, "u_rain"), wind_dir[0], wind_dir[1], (vblank_count % 1000000) / 60.0f, storm); gl.Uniform4fv(gl.GetUniformLocation(prog, "u_step"), 8, at[0]);
    gl.Uniform1f(gl.GetUniformLocation(prog, "u_much"), clear ? wet_pools() : storm ? 0.40f : 0.47f); gl.Uniform1f(gl.GetUniformLocation(prog, "u_clear"), (float)clear); gl.Uniform1f(gl.GetUniformLocation(prog, "u_ice"), clear ? frost_ice() : 0); gl.Uniform1f(gl.GetUniformLocation(prog, "u_bright"), sun_ready() ? 0.35f + 0.65f * sun_power : 1); gl.Uniform1f(gl.GetUniformLocation(prog, "u_flash"), storm_ready() ? storm_flash : 0);
    gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D, t_dep); gl.ActiveTexture(GL_TEXTURE2); gl.BindTexture(GL_TEXTURE_2D, t_col); gl.ActiveTexture(GL_TEXTURE0);
    gl.Disable(GL_DEPTH_TEST); gl.DepthMask(0); gl.Disable(GL_BLEND); gl.BindVertexArray(vao); gl.DrawArrays(GL_TRIANGLES, 0, 3); gl.DepthMask(1);
}
