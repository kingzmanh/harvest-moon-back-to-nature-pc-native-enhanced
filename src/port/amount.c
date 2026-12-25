/* How much of each thing: percent, from hmbtn.ini and the Video settings window. */
#include <stdlib.h>
#include <string.h>
#include "port.h"
#include "amount.h"

int ini_int(const char *name, int def);
static const struct { const char *name; int usual, most; } LIST[AMOUNTS] = {
    [AM_RAIN] = { "rain_amount", 100, 200 }, [AM_SNOWFALL] = { "snowfall_amount", 100, 200 }, [AM_FOG] = { "fog_thickness", 100, 150 }, [AM_LIGHTNING] = { "lightning_brightness", 100, 150 },
    [AM_BLIZZARD] = { "blizzard_strength", 100, 150 }, [AM_CLOUDS] = { "cloud_darkness", 100, 200 }, [AM_RAINBOW] = { "rainbow_brightness", 100, 200 }, [AM_FROST] = { "frost_amount", 100, 150 }, [AM_DEW] = { "dew_amount", 100, 200 },
    [AM_SHED] = { "tree_snow_amount", 100, 400 }, [AM_HOTSPRING] = { "hot_spring_steam", 100, 200 }, [AM_SEEDS] = { "dandelion_seeds_amount", 100, 300 }, [AM_SWALLOWS] = { "swallows_amount", 100, 300 }, [AM_PALS] = { "cat_and_dog_amount", 100, 300 }, [AM_TRACKS] = { "animal_tracks_amount", 100, 300 }, [AM_AFTER] = { "after_storm_amount", 100, 300 }, [AM_LILIES] = { "water_plants_amount", 100, 100 }, [AM_SHIP] = { "rocking_ship_amount", 100, 300 }, [AM_FOOD] = { "food_steam_amount", 100, 300 }, [AM_SMOKE] = { "smoke_thickness", 100, 200 },
    [AM_SHADOWS] = { "shadow_darkness", 100, 150 }, [AM_MOON] = { "moon_brightness", 100, 150 }, [AM_LAMPS] = { "lamp_brightness", 100, 200 }, [AM_ROOMS] = { "room_brightness", 100, 200 },
    [AM_FIREFLIES] = { "fireflies_amount", 100, 300 }, [AM_BUTTERFLIES] = { "butterflies_amount", 100, 200 }, [AM_BIRDS] = { "birds_amount", 100, 200 }, [AM_CRITTERS] = { "small_animals_amount", 100, 200 }, [AM_LEAVES] = { "leaves_amount", 100, 300 }, [AM_JUMP] = { "fish_jump_amount", 100, 400 }, [AM_THAW] = { "snow_melts_speed", 100, 300 }, [AM_DROPS] = { "snow_drops_amount", 100, 400 }, [AM_RAINDROPS] = { "rain_drops_amount", 100, 400 }, [AM_RAINDROPSPEED] = { "rain_drops_speed", 100, 300 }, [AM_ICE] = { "river_ice_width", 100, 200 }, [AM_DROPSPEED] = { "snow_drops_speed", 100, 300 },
    [VOL_NATURE] = { "nature_volume", 100, 200 }, [VOL_STEPS] = { "footsteps_volume", 100, 200 }, [VOL_THUNDER] = { "thunder_volume", 100, 150 }, [VOL_BLIZZARD] = { "blizzard_volume", 100, 200 },
    [VOL_INDOORS] = { "indoors_volume", 40, 100 }, [VOL_MILL] = { "mill_volume", 40, 100 }, [VOL_SHED] = { "tree_snow_volume", 40, 100 }, [VOL_JUMP] = { "fish_splash_volume", 40, 100 }, [VOL_CAT] = { "cat_volume", 40, 100 },
};
int port_amount[AMOUNTS] = { [0 ... AMOUNTS - 1] = 100 };
int sound_thunder = 1, sound_blizzard = 1, sound_indoors = 0, sound_mill = 0, sound_shed = 0, sound_jump = 1, sound_cat = 1;      /* the last three were too loud for him: off until somebody wants them */

const char *amount_name(int k) { return LIST[k].name; }
int amount_usual(int k) { return LIST[k].usual; }
int amount_most(int k) { return LIST[k].most; }
static int clip(int v, int most) { return v < 0 ? 0 : v > most ? most : v; }
void amounts_load(void) {
    const char *t = getenv("HMBTN_AMOUNTS"); int k;     /* tests: "rain_amount=50,mill_sound=1" */
    struct { const char *name; int *v; } on[] = { { "thunder_sound", &sound_thunder }, { "blizzard_sound", &sound_blizzard }, { "indoors_sound", &sound_indoors }, { "mill_sound", &sound_mill }, { "tree_snow_sound", &sound_shed }, { "fish_splash_sound", &sound_jump }, { "cat_sound", &sound_cat } };
    for (k = 0; k < AMOUNTS; k++) port_amount[k] = clip(ini_int(LIST[k].name, LIST[k].usual), LIST[k].most);
    for (k = 0; k < 7; k++) *on[k].v = ini_int(on[k].name, *on[k].v) != 0;
    while (t && *t) {
        int n = (int)strcspn(t, "="), v = t[n] ? atoi(t + n + 1) : 0;
        for (k = 0; k < AMOUNTS; k++) if ((int)strlen(LIST[k].name) == n && !strncmp(LIST[k].name, t, n)) port_amount[k] = clip(v, LIST[k].most);
        for (k = 0; k < 7; k++) if ((int)strlen(on[k].name) == n && !strncmp(on[k].name, t, n)) *on[k].v = v != 0;
        t = strchr(t, ','); if (t) t++;
    }
}

void own_sound(void (*make)(short *, int), short *pcm, int frames, int which, int on) {
    static short was[2048 * 2]; static float now[AMOUNTS]; static char known[AMOUNTS]; float to = on ? port_amount[which] / 100.0f : 0, v, step; int i, c;
    if (!known[which]) { known[which] = 1; now[which] = to; }
    if (frames > 2048 || frames <= 0 || (to == 1 && now[which] == 1)) { make(pcm, frames); return; }
    memcpy(was, pcm, sizeof(short) * 2 * frames); make(pcm, frames);
    for (v = now[which], step = (to - v) / frames, i = 0; i < frames; i++) for (v += step, c = 0; c < 2; c++) { float x = was[i * 2 + c] + (pcm[i * 2 + c] - was[i * 2 + c]) * v; pcm[i * 2 + c] = (short)(x > 32767 ? 32767 : x < -32768 ? -32768 : x); }
    now[which] = to;
}
