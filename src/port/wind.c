#include <math.h>
#include "wind.h"
#include "storm.h"
#include "fog.h"
#include "blizzard.h"
#include "mirror.h"

int port_wind = 100;
float wind_dir[2] = { WIND_AX, WIND_AZ }, wind_strength;
#define WEATHER 0x8007AD00u         /* 0 clear, 1 rain, 2 snow, 3 storm, 4 blizzard */
#define N 128
static float noise[N][N][2];        /* fits together at its edges */
static GLuint tex;
static double run;                  /* how far the gusts have come */
static float now, off[2];

static u32 rnd(u32 x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ x >> 16; }
static float smooth(float a, float b, float x) { x = (x - a) / (b - a); x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }

static void make_noise(void) {
    int x, y, c;
    for (c = 0; c < 2; c++) for (y = 0; y < N; y++) for (x = 0; x < N; x++) {
        int cells = c ? 16 : 8, s = N / cells, i = x / s, j = y / s;
        float fx = smooth(0, 1, (x % s) / (float)s), fy = smooth(0, 1, (y % s) / (float)s);
#define AT(a, b) (rnd((u32)(((a) % cells) + ((b) % cells) * 97 + c * 7919 + 1)) % 1000 / 999.0f)
        noise[y][x][c] = (AT(i, j) * (1 - fx) + AT(i + 1, j) * fx) * (1 - fy) + (AT(i, j + 1) * (1 - fx) + AT(i + 1, j + 1) * fx) * fy;
    }
}
static float sample(float u, float v, int c) {      /* what the card does with the picture */
    int x, y; float fx, fy;
    u = (u - floorf(u)) * N - 0.5f; v = (v - floorf(v)) * N - 0.5f;
    x = (int)floorf(u); y = (int)floorf(v); fx = u - x; fy = v - y;
    return (noise[y & N - 1][x & N - 1][c] * (1 - fx) + noise[y & N - 1][(x + 1) & N - 1][c] * fx) * (1 - fy)
         + (noise[(y + 1) & N - 1][x & N - 1][c] * (1 - fx) + noise[(y + 1) & N - 1][(x + 1) & N - 1][c] * fx) * fy;
}
float wind_at(float x, float z) {
    float a = x * WIND_AX + z * WIND_AZ, b = -x * WIND_AZ + z * WIND_AX, big = sample(a / 6400 - off[0], b / 12800, 0), small = sample(a / 2300 - off[1], b / 3100 - 0.37f, 1);
    return wind_strength * (0.12f + 1.05f * smooth(0.30f, 0.80f, big) * (0.70f + 0.60f * small) + 0.22f * small);
}

void wind_step(void) {
    static const float force[5] = { 0.55f, 0.75f, 0.60f, 1.30f, 1.20f };
    static u32 last; static float base = -1; static int test = -2;
    MIRROR(MR_WIND, last, PIECE(run), PIECE(base), PIECE(last)); if (mirror_new && (!(run > -1e9 && run < 1e9) || !(base > -1e9 && base < 1e9))) run = base = 0;      /* the same gust for both */
    u32 d = vblank_count - last; int w = (s16)RD16(WEATHER); float dt, t, want, swell, a;
    if (test == -2) { test = getenv("HMBTN_WEATHER") ? atoi(getenv("HMBTN_WEATHER")) : -1; make_noise(); }     /* tests: the wind of another weather */
    if (test >= 0) w = test;
    last = vblank_count; if (d > 30) d = 30;
    dt = d / 60.0f; now = (vblank_count % 1000000) / 60.0f; t = now;
    want = (w == 3 && storm_ready() ? 1.85f : w == 4 && blizzard_ready() ? 1.20f + 0.60f * blizzard_fury() : force[w >= 0 && w < 5 ? w : 0]) * port_wind / 100.0f * (w == 0 ? 1 - 0.5f * fog_now : 1);       /* fog only lies in still air */
    base = base < 0 ? want : base + (want - base) * (1 - expf(-dt / 4));
    swell = 0.5f * sinf(t * 0.31f) + 0.3f * sinf(t * 0.137f + 2) + 0.2f * sinf(t * 0.73f + 1);       /* it freshens and dies down */
    wind_strength = base * (0.95f + 0.35f * swell);
    a = atan2f(WIND_AZ, WIND_AX) + 0.22f * sinf(t * 0.083f) + 0.10f * sinf(t * 0.29f + 1);
    wind_dir[0] = cosf(a); wind_dir[1] = sinf(a);
    run += dt * (380 + 820 * wind_strength) * (port_wind > 0);
    off[0] = (float)fmod(run / 6400, 1); off[1] = (float)fmod(run * 1.3 / 2300, 1);
}

void wind_uniforms(GLuint p) {
    gl.ActiveTexture(GL_TEXTURE4);
    if (!tex) {
        gl.GenTextures(1, &tex); gl.BindTexture(GL_TEXTURE_2D, tex); gl.TexStorage2D(GL_TEXTURE_2D, 1, GL_RG16F, N, N); gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
        gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, N, N, GL_RG, GL_FLOAT, noise);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT); gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    }
    gl.BindTexture(GL_TEXTURE_2D, tex); gl.ActiveTexture(GL_TEXTURE0);
    gl.Uniform4f(gl.GetUniformLocation(p, "u_wind"), wind_dir[0], wind_dir[1], wind_strength, now); gl.Uniform2f(gl.GetUniformLocation(p, "u_windrun"), off[0], off[1]);
}
