/* falls.h: a part of water.c. The two waterfalls, as large as the game's own and in the same places: the curtain that
 * comes down into the goddess' pond, and the lake that runs over the edge of the cliff.
 * A drop keeps its place in the pattern from the edge down to the foot, so the pattern is drawn out the faster
 * it falls (f_b.z: the seconds it has been falling). Then foam, thrown drops and spray. */
#define FV 12              /* place, how far from its sides; which, across it, seconds, how far it has dropped; the way it faces, layer */
#define FALL_MOST 30000
#define LAYERS 3
static float fall_time, fall_len, fall_v0;
static void fall_mesh(int kind, int cols, int rows, const float (*way)[2], int nway_) {
    static const u8 six[6] = { 0, 1, 2, 2, 1, 3 }; static float (*g)[FV]; int l, i, j, k, W = cols + 1;
    if (!g) g = malloc(sizeof *g * 4000);
    for (l = 0; l < LAYERS; l++) {
        float len = 0, T = 0; for (k = 1; k < nway_; k++) len += hypotf(way[k][0] - way[k - 1][0], way[k][1] - way[k - 1][1]);
        for (j = 0; j <= rows; j++) {
            /* where that is along the way down */
            float s = len * j / rows, a = 0, px, py, dx = 0, dy = 1, d, v; for (k = 1; k < nway_ - 1; k++) { d = hypotf(way[k][0] - way[k - 1][0], way[k][1] - way[k - 1][1]); if (a + d >= s) break; a += d; }
            d = hypotf(way[k][0] - way[k - 1][0], way[k][1] - way[k - 1][1]); dx = (way[k][0] - way[k - 1][0]) / d; dy = (way[k][1] - way[k - 1][1]) / d; px = way[k - 1][0] + dx * (s - a); py = way[k - 1][1] + dy * (s - a);
            if (j) { v = sqrtf(fall_v0 * fall_v0 + 2 * 560 * fmaxf(py - way[0][1], 0)); T += len / rows / v; }
            for (i = 0; i <= cols; i++) {
                float u = (float)i / cols, *q = g[j * W + i], n[3], off = 14.0f * l, m;
                if (kind == 0) {        /* round a long oval, its seam at the back */
                    float c = 3.14159265f * (1 + 2 * u), e = cosf(c), f = sinf(c); q[0] = drop.x + e * 190; q[2] = drop.z + f * 205 + (f > 0 ? 1 : -1) * drop.half * fminf(1, fabsf(f) * 1.6f); n[0] = e; n[1] = 0; n[2] = fabsf(f) < 0.6f ? 0.45f * f : f;
                    q[1] = py; q[3] = 1; q[5] = u * 2700;
                } else {                /* a sheet, bent back at its sides; at the near side one sees it end on */
                    float side = u < 0.16f ? 1 - u / 0.16f : 0, e = u < 0.16f ? -1 : (u - 0.16f) / 0.84f * 2 - 1, back = 132 * powf(fabsf(e), 3.5f) + 190 * side, hang = fminf(1, fmaxf(0, (py + 1545) / 700));
                    q[0] = px - back * (0.25f + 0.75f * hang); q[1] = py + 6 * fabsf(e); q[2] = drop.z + e * 398 + 40 * side; n[0] = dy; n[1] = -dx; n[2] = side > 0 ? -1.2f : 0.9f * e * e * e; if (side > 0) n[0] *= 0.35f;
                    q[3] = fminf(1, 8 * fminf(u, 1 - u)); q[5] = u * 1080;
                }
                m = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]); for (k = 0; k < 3; k++) { q[8 + k] = n[k] / m; q[k] += off * n[k] / m; }
                q[4] = 2 + 0.1f * kind; q[6] = T; q[7] = kind ? fmaxf(py - way[0][1], 0) : 900 + py - way[0][1]; q[11] = (float)l;
            }
        }
        for (j = 0; j < rows; j++) for (i = 0; i < cols; i++) for (k = 0; k < 6 && lake.nfallv < FALL_MOST; k++) memcpy(lake.fall + FV * lake.nfallv++, g[(j + (six[k] >> 1)) * W + i + (six[k] & 1)], sizeof(float) * FV);
    }
}
static void falls_area(int place) {
    lake.nfallv = 0; drop.wide = 0;
    if (place == 12) {
        static const float way[2][2] = { { 0, -5092 }, { 0, -1880 } }; drop.x = -10500; drop.y = -1892; drop.z = 9200; drop.half = 364; drop.wide = 205; drop.top = -5092; drop.pool = 1; fall_v0 = 620; fall_mesh(0, 44, 24, way, 2);
        /* steam over the hot spring */
        { static const float at[6] = { -9000, 6460, 1020, 1040, -1836, 46 }; static const u8 six[6] = { 0, 1, 2, 2, 1, 3 }; int l, i;
          for (l = 0; l < 14; l++) for (i = 0; i < 6; i++) { float *d = lake.fall + FV * lake.nfallv++, u = (six[i] & 1) * 2 - 1.0f, w = (six[i] >> 1) * 2 - 1.0f; memset(d, 0, sizeof(float) * FV); d[0] = at[0] + u * at[2]; d[1] = at[4] - (l + 0.5f) * at[5]; d[2] = at[1] + w * at[3]; d[3] = (l + 0.5f) / 14; d[4] = 3; d[5] = u; d[6] = w; } }
    } else if (place == 13) {
        static const float way[][2] = { { -2960, -1556 }, { -2760, -1556 }, { -2600, -1552 }, { -2440, -1532 }, { -2290, -1484 }, { -2152, -1408 }, { -2030, -1288 }, { -1920, -1130 }, { -1836, -950 }, { -1784, -760 }, { -1764, -560 }, { -1760, -300 }, { -1760, 1240 } };
        drop.x = -1800; drop.y = 1200; drop.z = 9198; drop.half = 380; drop.wide = 150; drop.top = -1300; drop.pool = 0; fall_v0 = 330; fall_mesh(1, 40, 46, way, 13);
    }
}

/* ------------------------------------------------------------ shaders */
static const char *FVS =
"#version 450 core\n"
"layout(location=0) in vec4 a; layout(location=1) in vec4 b; layout(location=2) in vec4 c; uniform mat3 u_r; uniform vec3 u_t, u_p; out vec3 f_w; out vec4 f_b, f_n; out float f_z, f_a;\n"
"void main() { f_w = a.xyz; f_a = a.w; f_b = b; f_n = c; vec3 v = u_r * f_w + u_t; f_z = v.z; gl_Position = vec4((u_p.xy * v.z + v.xy * u_p.z) / vec2(512.0, 256.0) - v.z, 4.0, v.z); }\n";
static const char *FFS =
"#version 450 core\n" SUN_GLSL
"in vec3 f_w; in vec4 f_b, f_n; in float f_z, f_a; out vec4 o; layout(binding=10) uniform sampler2D u_noise; layout(binding=1) uniform sampler2D u_depth; uniform mat3 u_r; uniform vec3 u_t; uniform vec4 u_day; uniform vec3 u_col, u_sunny; uniform float u_foot;\n"
"float bump(vec2 p) { return texture(u_noise, p).z * 0.5 + 0.5; }\n"
"void main() {\n"
"  float t = u_day.z, d = texelFetch(u_depth, clamp(ivec2(gl_FragCoord.xy), ivec2(0), textureSize(u_depth, 0) - 1), 0).r, gap = (d > 0.0 ? 4.0 / d : 1e6) - f_z;\n"
"  if (f_b.x > 2.5) { if (u_day.w > 0.5) discard;\n"
"    float up = f_a; vec2 p = f_w.xz + vec2(40.0, 26.0) * t + up * vec2(160.0, 60.0); float n = 0.55 * bump(p / 1700.0 + vec2(0.0, up * 0.35 - t * 0.022)) + 0.45 * bump(p.yx / 760.0 + vec2(up * 0.6 - t * 0.045, 0.3));\n"
"    float r = length(f_b.yz) + 0.25 * (n - 0.5), k = smoothstep(0.36 + 0.30 * up, 0.86, n) * (1.0 - smoothstep(0.45, 0.95, r)) * (1.0 - up) * 0.21 * smoothstep(0.0, 60.0, gap); o = vec4(u_col * 0.94, k); return; }\n"
"  bool sheet = f_b.x > 2.05; vec3 V = normalize(f_w + inverse(u_r) * u_t), n = normalize(f_n.xyz); float ndv = -dot(n, V); if (ndv < 0.0) discard;\n"
"  float L = f_n.w, h = f_b.y, fell = f_b.w, ph = f_b.z - t;\n"
/* ropes that hang for long, clumps that tumble down in them, threads */
"  h += 22.0 * texture(u_noise, vec2(h / 1300.0 + L * 0.21, ph / 2.6)).x * smoothstep(100.0, 900.0, fell);\n"
"  vec4 rope = texture(u_noise, vec2(h / 1080.0 + L * 0.31, ph / 7.0 + L * 0.17)), clump = texture(u_noise, vec2(h / 640.0 + L * 0.53 + 0.1, ph / 1.7 + L * 0.29)), thread = texture(u_noise, vec2(h / 230.0 + L * 0.41, ph / 2.3 + 0.4)), fine = texture(u_noise, vec2(h / 96.0 + L * 0.23, ph / 1.5 + 0.7));\n"
"  float D = 0.42 * rope.z + mix(0.20, 0.44, smoothstep(300.0, 1600.0, fell)) * clump.z + 0.42 * thread.z + 0.26 * fine.z, age = smoothstep(40.0, 1500.0, fell), low = smoothstep(420.0, 0.0, u_foot - f_w.y);\n"
"  float body = smoothstep(-0.95, 0.95, D + 1.05 * age - 0.78 + 0.8 * low);\n"
/* each clump has a lit side and a side in shade */
"  vec3 side = normalize(cross(n, vec3(0.0, 1.0, 0.0)) + 1e-4), m = normalize(n - side * (0.30 * clump.x + 0.24 * rope.x + 0.24 * thread.x + 0.16 * fine.x) * mix(0.4, 1.0, age) + vec3(0.0, 0.30 * clump.y + 0.12 * thread.y, 0.0) * mix(0.5, 1.0, age));\n"
"  float turn = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) * 6.2832, lit = 1.0; if (u_sunk.x > 0.5) lit = 1.0 - sun_shadow(f_w + n * 40.0, n, turn, 8);\n"
"  float sun = clamp(dot(m, u_sunny) * 0.62 + 0.38, 0.0, 1.0) * lit * (1.0 - 0.8 * u_day.y) * u_day.x, sky = 0.5 - 0.5 * m.y;\n"
"  vec3 clear_ = mix(vec3(0.16, 0.44, 0.70), vec3(0.30, 0.62, 0.84), 0.5 + 0.35 * D), foam = mix(vec3(0.50, 0.69, 0.85), vec3(0.97, 0.99, 1.0), smoothstep(-0.70, 0.95, D + 0.35 * low));\n"
"  vec3 col = mix(clear_, foam, body) * u_col * (0.60 + 0.15 * sky + 0.30 * sun);\n"
"  col += vec3(1.0, 0.97, 0.90) * sun * pow(max(dot(reflect(V, m), u_sunny), 0.0), 24.0) * mix(0.55, 0.12, body);\n"
/* thin where it ends, whole in the middle; the outer layer is only the clumps that fly ahead */
"  float k = L < 0.5 ? mix(sheet ? 0.95 : 0.84, 0.98, body) : smoothstep(L < 1.5 ? -0.15 : 0.35, L < 1.5 ? 0.75 : 1.15, D + 0.25 * age) * 0.90 * age;\n"
"  float rim = sheet ? f_a : 1.0; k *= smoothstep(0.02, 0.45, rim + 0.30 * D * age - 0.10 * L) * smoothstep(sheet ? -0.10 : 0.04, sheet ? 0.12 : 0.42, ndv + 0.16 * D - 0.05 * L);\n"
"  if (sheet) k *= mix(smoothstep(0.02, 0.42, f_b.z), 1.0, step(1.2, f_b.z)); k *= smoothstep(0.0, sheet ? 24.0 : 50.0, gap);\n"
"  if (u_day.w > 0.5 && k < 0.6) discard;\n"        /* the second time only its depth is kept: what comes later must not shine through */
"  o = vec4(min(col, vec3(1.0)), clamp(k, 0.0, 1.0));\n"
"}\n";
/* drops that jump out of the foot, some that part from the curtain, and spray that drifts away */
#define DROPS 260
#define FLYING 110
#define PUFFS 46
static const char *PVS =
"#version 450 core\n"
"uniform mat3 u_r; uniform vec3 u_t, u_p; uniform vec4 u_foot, u_how; out vec2 f_q; out vec4 f_k; out float f_z;\n"      /* foot: place, half its length; how: half its width, seconds, its top, is there a pool */
"float h1(float n) { return fract(sin(n * 12.9898) * 43758.5453); }\n"
"void main() {\n"
"  int id = gl_VertexID / 6, c = int[6](0, 1, 2, 2, 1, 3)[gl_VertexID % 6]; float s = float(id) + 1.0, kind = id < 260 ? 0.0 : id < 370 ? 1.0 : 2.0, life = kind < 0.5 ? 0.75 + 0.55 * h1(s) : kind < 1.5 ? 1.5 : 3.4 + 1.6 * h1(s), T = u_how.y / life + h1(s + 0.31), turn = floor(T), t = (T - turn) * life; s += mod(turn, 997.0) * 401.0;\n"
"  float a = 6.2832 * h1(s + 0.7), along = (2.0 * h1(s + 1.3) - 1.0) * u_foot.w, r = u_how.x * (0.85 + 0.35 * h1(s + 2.1)); vec2 w = vec2(cos(a), sin(a)); if (kind > 1.5 && w.x - w.y < -0.2) w = -w; vec3 p = u_foot.xyz + vec3(w.x * r, 0.0, w.y * r + along), v; f_q = vec2(c & 1, c >> 1) * 2.0 - 1.0; vec2 size; float k;\n"
"  if (kind < 0.5) { float up = 230.0 + 330.0 * h1(s + 3.7) * h1(s + 4.4); v = vec3(w.x * (60.0 + 190.0 * h1(s + 5.2)), -up, w.y * (60.0 + 190.0 * h1(s + 5.2))); p += v * t + vec3(0.0, 420.0 * t * t, 0.0); v.y += 840.0 * t; k = p.y > u_foot.y ? 0.0 : 0.85 * u_how.w; size = vec2(5.0 + 5.0 * h1(s + 6.0)); }\n"
"  else if (kind < 1.5) { float y0 = mix(u_how.z, u_foot.y - 500.0, h1(s + 8.0)); p = u_foot.xyz + vec3(w.x * u_how.x * 1.10, 0.0, w.y * u_how.x * 1.10 + along); p.y = y0 + 420.0 * t + 420.0 * t * t; v = vec3(0.0, 420.0 + 840.0 * t, 0.0); p.xz += w * 26.0 * t; k = p.y > u_foot.y ? 0.0 : 0.55 * smoothstep(0.0, 0.2, t) * (1.0 - smoothstep(1.0, 1.5, t)); size = vec2(4.0 + 4.0 * h1(s + 6.0)); }\n"
"  else { float g = t / life; p += vec3(w.x * 90.0 + 34.0, 0.0, w.y * 90.0 + 16.0) * t * 0.9; p.y -= 30.0 + 95.0 * t * (1.0 - 0.35 * g); v = vec3(0.0); size = vec2(mix(90.0, 300.0, sqrt(g)) * (0.8 + 0.4 * h1(s + 6.0))); k = 0.34 * smoothstep(0.0, 0.18, g) * (1.0 - smoothstep(0.35, 1.0, g)); }\n"
"  vec3 q = u_r * p + u_t; vec2 way = (u_r * v).xy; float l = length(way); vec2 d = l > 1.0 ? way / l : vec2(0.0, 1.0); float longer = kind < 1.5 ? 1.0 + l / 420.0 : 1.0; q.xy += f_q.x * size.x * vec2(d.y, -d.x) + f_q.y * size.y * longer * d;\n"
"  f_z = q.z; f_k = vec4(k, kind, h1(s + 9.0), t); gl_Position = k > 0.0 ? vec4((u_p.xy * q.z + q.xy * u_p.z) / vec2(512.0, 256.0) - q.z, kind > 1.5 ? 4.0 * q.z / (q.z - 420.0) : 4.0, q.z) : vec4(0.0, 0.0, 9.0, 1.0);\n"
"}\n";
static const char *PFS =
"#version 450 core\n"
"in vec2 f_q; in vec4 f_k; in float f_z; out vec4 o; uniform vec3 u_col; layout(binding=10) uniform sampler2D u_noise; layout(binding=1) uniform sampler2D u_depth;\n"
"void main() {\n"
"  float r = length(f_q), d = texelFetch(u_depth, clamp(ivec2(gl_FragCoord.xy), ivec2(0), textureSize(u_depth, 0) - 1), 0).r, gap = (d > 0.0 ? 4.0 / d : 1e6) - f_z, k = f_k.x;\n"
"  if (f_k.y > 1.5) { float n = texture(u_noise, f_q * 0.11 + vec2(f_k.z * 7.0, f_k.z * 3.0 - f_k.w * 0.012)).z; k *= smoothstep(1.0, 0.1, r + 0.22 * n) * smoothstep(0.0, 160.0, gap); o = vec4(u_col * vec3(0.93, 0.97, 1.0), k); }\n"
"  else o = vec4(u_col * vec3(0.96, 0.99, 1.0), k * smoothstep(1.0, 0.45, r));\n"
"}\n";
static GLuint pprog;
static void falls_draw(const view_t *v, int sunny) {
    static const float still[3] = { -0.60f, -0.75f, -0.28f }; const float *s = sunny ? sun_dir : still; int k, wt = RD16(WEATHER); float l[3], now = (vblank_count % 1000000) / 60.0f;
    if (!lake.nfallv || !points_in_sight(v, lake.fall, lake.nfallv, FV, 5)) return;
    for (k = 0; k < 3; k++) l[k] = (sunny ? 0.66f + 0.38f * sun_lit[k] * sun_power : 0.94f) * (wt ? 0.85f : 1);
    gl.UseProgram(fprog); if (sunny) sun_uniforms(fprog); else gl.Uniform4f(gl.GetUniformLocation(fprog, "u_sunk"), 0, 1, 1, 1);
    gl.UniformMatrix3fv(gl.GetUniformLocation(fprog, "u_r"), 1, 1, v->m); gl.Uniform3f(gl.GetUniformLocation(fprog, "u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(gl.GetUniformLocation(fprog, "u_p"), v->ox, v->oy, v->h);
    gl.Uniform4f(gl.GetUniformLocation(fprog, "u_day"), sunny ? sun_power : 1, wt ? 1.0f : 0.0f, now, 0); gl.Uniform3f(gl.GetUniformLocation(fprog, "u_col"), l[0], l[1], l[2]); gl.Uniform3f(gl.GetUniformLocation(fprog, "u_sunny"), s[0], s[1], s[2]); gl.Uniform1f(gl.GetUniformLocation(fprog, "u_foot"), drop.y);
    gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D, t_dep); gl.ActiveTexture(GL_TEXTURE10); gl.BindTexture(GL_TEXTURE_2D, t_noise); gl.ActiveTexture(GL_TEXTURE0);
    gl.Enable(GL_DEPTH_TEST); gl.DepthFunc(GL_GEQUAL); gl.DepthMask(0); gl.Enable(GL_BLEND); gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD); gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    gl.BindVertexArray(fvao); gl.DrawArrays(GL_TRIANGLES, 0, lake.nfallv - (hotspring_ready() ? 14 * 6 : 0));        /* the haze over the hot spring comes last; the real steam replaces it */
    if (drop.wide > 0) {
        gl.UseProgram(pprog); gl.UniformMatrix3fv(gl.GetUniformLocation(pprog, "u_r"), 1, 1, v->m); gl.Uniform3f(gl.GetUniformLocation(pprog, "u_t"), v->t[0], v->t[1], v->t[2]); gl.Uniform3f(gl.GetUniformLocation(pprog, "u_p"), v->ox, v->oy, v->h); gl.Uniform3f(gl.GetUniformLocation(pprog, "u_col"), l[0], l[1], l[2]);
        gl.Uniform4f(gl.GetUniformLocation(pprog, "u_foot"), drop.x, drop.y, drop.z, drop.half); gl.Uniform4f(gl.GetUniformLocation(pprog, "u_how"), drop.wide, now, drop.top, (float)drop.pool);
        gl.DrawArrays(GL_TRIANGLES, 0, 6 * (DROPS + FLYING + PUFFS));
    }
    gl.UseProgram(fprog); gl.Uniform4f(gl.GetUniformLocation(fprog, "u_day"), sunny ? sun_power : 1, wt ? 1.0f : 0.0f, now, 1); gl.DepthMask(1); gl.BlendFuncSeparate(GL_ZERO, GL_ONE, GL_ZERO, GL_ONE); gl.DrawArrays(GL_TRIANGLES, 0, lake.nfallv);
    gl.Disable(GL_BLEND); gl.DepthMask(1);
}
