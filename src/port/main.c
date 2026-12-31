/* Harvest Moon: Back to Nature for PC. Finds the player's disc image, loads
 * the program's data from it and runs the recompiled program. */
#include <stdlib.h>
#include <SDL.h>
#include <direct.h>
#include "tracks.h"
#include "port.h"
#include "dish.h"
#include "amount.h"
#include "second.h"

#define EXE_NAME "SLUS_011.15"
extern int port_fullscreen;
int import_disc(const char *file, const char *folder), import_ask(void);

/* hmbtn.ini: "name = value" lines */
int ini_int(const char *name, int def) {
    FILE *f = fopen("hmbtn.ini", "r");
    char line[256];
    int v = def, n = (int)strlen(name);
    if (!f) return def;
    while (fgets(line, sizeof line, f))
        if (!_strnicmp(line, name, n) && strchr(" =\t", line[n]) && strchr(line, '=')) v = atoi(strchr(line, '=') + 1);
    fclose(f);
    return v;
}
/* a setting changed while playing is written back; the other lines stay as they are */
void ini_save(const char *name, int v) {
    static char text[16384]; char out[256]; int n = (int)strlen(name), len = 0, i, found = 0;
    FILE *f = fopen("hmbtn.ini", "r"), *o;
    if (f) { len = (int)fread(text, 1, sizeof text - 1, f); if (!feof(f)) { fclose(f); return; } fclose(f); }
    text[len] = 0;
    if (!(o = fopen("hmbtn.ini", "w"))) return;
    snprintf(out, sizeof out, "%s = %d\n", name, v);
    for (i = 0; i < len; ) {
        int e = i; while (e < len && text[e] != '\n') e++;
        if (e < len) e++;
        if (!_strnicmp(text + i, name, n) && strchr(" =\t", text[i + n])) { if (!found) fputs(out, o); found = 1; }
        else fwrite(text + i, 1, e - i, o);
        i = e;
    }
    if (!found) { if (len && text[len - 1] != '\n') fputc('\n', o); fputs(out, o); }
    fclose(o);
}
static int setting(const char *env, const char *name, int def) { return getenv(env) ? atoi(getenv(env)) : ini_int(name, def); }

static int try_disc(const char *path) {
    u32 lba, size;
    if (!disc_open(path)) return 0;
    if (!disc_find_file(EXE_NAME, &lba, &size)) {
        rt_log("%s: not Harvest Moon: Back to Nature (USA)\n", path);
        return 0;
    }
    rt_log("disc: %s\n", path); second_disc(path);
    return 1;
}

static int find_disc(int argc, char **argv) {
    static const char *guess[] = {
        "Harvest Moon - Back to Nature (USA).bin",
        "disc\\Harvest Moon - Back to Nature (USA).bin",
        "gamedata\\Harvest Moon - Back to Nature (USA).bin",
    };
    char line[1024];
    FILE *f;
    int i;
    if (argc > 1 && try_disc(argv[1])) return 1;
    if (getenv("HMBTN_DISC") && try_disc(getenv("HMBTN_DISC"))) return 1;
    if ((f = fopen("discimage.txt", "r"))) {
        if (!fgets(line, sizeof line, f)) line[0] = 0;
        fclose(f);
        line[strcspn(line, "\r\n")] = 0;
        if (line[0] && try_disc(line)) return 1;
    }
    for (i = 0; i < (int)(sizeof guess / sizeof guess[0]); i++) if (try_disc(guess[i])) return 1;
    return 0;
}

/* a crash writes where it happened to hmbtn.log (addresses relative to
 * the exe, for addr2line) */
#include <windows.h>
static LONG WINAPI crash_handler(EXCEPTION_POINTERS *ep) {
    void *frames[32];
    HMODULE base = GetModuleHandleA(0);
    USHORT n = RtlCaptureStackBackTrace(0, 32, frames, 0), i;
    rt_log("CRASH: code %08lx at exe+%llx (data %llx)\n", ep->ExceptionRecord->ExceptionCode,
           (unsigned long long)((u8 *)ep->ExceptionRecord->ExceptionAddress - (u8 *)base),
           ep->ExceptionRecord->NumberParameters > 1 ? (unsigned long long)ep->ExceptionRecord->ExceptionInformation[1] : 0ull);
    for (i = 0; i < n; i++) rt_log("  frame exe+%llx\n", (unsigned long long)((u8 *)frames[i] - (u8 *)base));
#ifdef REC_TRACE
    rt_log("  game function %08x\n", rt_cur_fn);
#endif
    return EXCEPTION_EXECUTE_HANDLER;   /* ends the program without a system dialog */
}

extern int port_catch, port_lamp, port_cast, port_raindrops, port_ice, port_drops, port_thaw, port_jump, port_mill, port_shed, port_dew, port_frost, port_indoors, port_mud, port_shooting, port_steps, port_blizzard, port_hotspring, port_wet, port_soil, port_breath, port_steam, port_widescreen, port_graphics_card, port_grass, port_trees, port_wind, port_rain, port_sun, port_flats, port_storm, port_shake, port_flowers, port_snow, port_water, port_butterflies, port_birds, port_fish, port_weeds, port_crops, port_wild, port_moon, port_lights, port_fireflies, port_fireworks, port_nature, port_leaves, port_apples, port_smoke, port_rainbow, port_nightsky, port_gulls, port_critters, port_stones, port_wood, port_sand, port_fog, port_clouds;
int main(int argc, char **argv) {
    u32 lba, size, i;
    u8 *exe, sec[2352];
    SetUnhandledExceptionFilter(crash_handler);
    SDL_SetMainReady();
    port_hidden = getenv("HMBTN_HIDDEN") ? atoi(getenv("HMBTN_HIDDEN")) : 0;      /* tests: no window, no sound */
    timers_turbo = getenv("HMBTN_TURBO") != 0;      /* tests: as fast as it goes */
    rt_log("Harvest Moon: Back to Nature - PC native port (%d-bit)\n", (int)sizeof(void *) * 8);
    if (argc > 2 && !strcmp(argv[1], "--import")) return import_disc(argv[2], argc > 3 ? argv[3] : ".");      /* the installer's step */
    if (!find_disc(argc, argv) && (port_hidden || !import_ask() || !find_disc(argc, argv))) {
        platform_message("Harvest Moon: Back to Nature", "The disc image of Harvest Moon: Back to Nature (USA) was not found.\n"
                         "Start the game again and pick it.");
        return 1;
    }
    gpu_scale = setting("HMBTN_SCALE", "scale", 4);
    gpu_scale = gpu_scale < 1 ? 1 : gpu_scale > 8 ? 8 : gpu_scale;
    gpu_hd = gpu_scale > 1;
    gpu_smooth = setting("HMBTN_SMOOTH", "smooth_textures", 0);
    port_graphics_card = setting("HMBTN_GPU", "graphics_card", 1);
    port_widescreen = setting("HMBTN_WIDESCREEN", "widescreen", 1);
    { extern int port_sixty; port_sixty = setting("HMBTN_SIXTY", "sixty_pictures", 1); }
    port_grass = setting("HMBTN_GRASS", "grass", 1);
    port_flowers = setting("HMBTN_FLOWERS", "flowers", 1);
    port_butterflies = setting("HMBTN_BUTTERFLIES", "butterflies", 1);
    port_birds = setting("HMBTN_BIRDS", "birds", 1);
    port_water = setting("HMBTN_WATER", "water", 1);
    port_weeds = setting("HMBTN_WEEDS", "weeds", 1);
    port_gulls = setting("HMBTN_GULLS", "seagulls", 1) != 0;
    { extern int port_swallows; port_swallows = setting("HMBTN_SWALLOWS", "swallows", 1) != 0; }
    port_critters = setting("HMBTN_CRITTERS", "small_animals", 1) != 0;
    port_moon = setting("HMBTN_MOON", "moonlight", 1) != 0;
    port_leaves = setting("HMBTN_LEAVES", "falling_leaves", 1) != 0;
    { extern int port_lilies; port_lilies = setting("HMBTN_WATERPLANTS", "water_plants", 1) != 0; }
    { extern int port_after; port_after = setting("HMBTN_AFTER", "after_storm", 1) != 0; }
    { extern int port_seeds; port_seeds = setting("HMBTN_SEEDS", "dandelion_seeds", 1) != 0; }
    port_apples = setting("HMBTN_APPLES", "apples", 1) != 0;
    port_wild = setting("HMBTN_WILDFLOWERS", "wild_things", 1) != 0;
    port_nightsky = setting("HMBTN_NIGHTSKY", "night_sky", 1) != 0;
    port_mill = setting("HMBTN_MILL", "water_mill", 1) != 0;
    { extern int port_ship; port_ship = setting("HMBTN_SHIP", "rocking_ship", 1) != 0; }
    port_catch = setting("HMBTN_CATCH", "caught_fish", 1) != 0;
    port_lamp = setting("HMBTN_LAMP", "angler_light", 1) != 0;
    port_cast = setting("HMBTN_CAST", "line_splash", 1) != 0;
    port_jump = setting("HMBTN_JUMPING", "jumping_fish", 1) != 0;
    port_tracks = setting("HMBTN_ANIMALTRACKS", "animal_tracks", 1) != 0; port_shed = setting("HMBTN_TREESNOW", "tree_snow", 1) != 0; port_thaw = setting("HMBTN_THAW", "snow_melts", 1) != 0; port_raindrops = setting("HMBTN_RAINDROPS", "rain_drops", 1) != 0; port_ice = setting("HMBTN_ICE", "river_ice", 1) != 0; port_drops = setting("HMBTN_SNOWDROPS", "snow_drops", 1) != 0;
    port_dew = setting("HMBTN_DEW", "dew", 1) != 0;
    port_frost = setting("HMBTN_FROST", "frost", 1) != 0;
    port_indoors = setting("HMBTN_INDOORS", "weather_indoors", 1) != 0;
    port_mud = setting("HMBTN_MUD", "muddy_footprints", 1) != 0;
    port_shooting = setting("HMBTN_SHOOTING", "shooting_stars", 1) != 0;
    { extern int port_rooms; port_rooms = setting("HMBTN_ROOMS", "room_light", 1) != 0; }
    port_rainbow = setting("HMBTN_RAINBOW", "rainbow", 1) != 0; port_wet = setting("HMBTN_WET", "wet_mornings", 1) != 0;
    port_smoke = setting("HMBTN_SMOKE", "chimney_smoke", 1) != 0;
    port_nature = setting("HMBTN_NATURE", "nature_sounds", 1) != 0;
    port_fireflies = setting("HMBTN_FIREFLIES", "fireflies", 1) != 0;
    port_fireworks = setting("HMBTN_FIREWORKS", "fireworks", 1) != 0;
    port_soil = setting("HMBTN_SOIL", "farm_soil", 1) != 0;
    port_breath = setting("HMBTN_BREATH", "winter_breath", 1) != 0;
    port_blizzard = setting("HMBTN_BLIZZARD", "blizzard", 1) != 0;
    port_steps = setting("HMBTN_STEPS", "footsteps", 1) != 0;
    port_hotspring = setting("HMBTN_HOTSPRING", "hot_spring", 1) != 0;
    port_steam = setting("HMBTN_STEAM", "kitchen_steam", 1) != 0;
    port_dish = setting("HMBTN_FOODSTEAM", "food_steam", 1) != 0;
    port_lights = setting("HMBTN_LIGHTS", "night_lights", 1) != 0;
    port_crops = setting("HMBTN_CROPS", "crops", 1);
    port_stones = setting("HMBTN_STONES", "stones", 1);
    port_wood = setting("HMBTN_WOOD", "wood", 1);
    port_fish = setting("HMBTN_FISH", "fish", 1);
    port_snow = setting("HMBTN_SNOW", "snow", 1);
    port_trees = setting("HMBTN_TREES", "trees", 1);
    port_wind = setting("HMBTN_WIND", "wind", 100);
    port_rain = setting("HMBTN_RAIN", "rain", 1);
    { extern int port_ropes; port_ropes = setting("HMBTN_ROPES", "beach_ropes", 1) != 0; }
    port_sand = setting("HMBTN_SAND", "sand", 1);
    port_fog = setting("HMBTN_FOG", "fog", 1);
    port_sun = setting("HMBTN_SUN", "sun", 1);
    port_clouds = setting("HMBTN_CLOUDS", "cloud_shadows", 1);
    port_flats = setting("HMBTN_FLATS", "real_shadows", 1);
    port_storm = setting("HMBTN_STORM", "storm", 1);
    { extern int port_cat, port_catcoat, port_catshape, port_catplays; port_catplays = setting("HMBTN_CATPLAYS", "cat_plays", 1) != 0; port_cat = setting("HMBTN_CAT", "cat", 1) != 0; { extern int port_catdog; port_catdog = setting("HMBTN_CATDOG", "cat_and_dog", 1) != 0; } { extern int port_cathouse, port_catbasket, port_catinner; port_cathouse = setting("HMBTN_CATHOUSE", "cat_house", 1) != 0; port_catbasket = setting("HMBTN_CATBASKET", "cat_basket", 1) != 0; port_catinner = setting("HMBTN_CATINNER", "cat_inner_bowl", 1) != 0; } port_catcoat = setting("HMBTN_CATCOLOUR", "cat_colour", 0) & 3; port_catshape = setting("HMBTN_CATSHAPE", "cat_shape", 0) == 1; }
    port_shake = setting("HMBTN_SHAKE", "storm_shake", 0); amounts_load();
    port_fullscreen = setting("HMBTN_FULLSCREEN", "fullscreen", 0);
    port_coop = setting("HMBTN_COOP", "coop", 0) != 0; port_coopview = setting("HMBTN_COOPVIEW", "coop_screen", 0); if (port_coopview < 0 || port_coopview > 2) port_coopview = 0; port_cooppads = setting("HMBTN_COOPPADS", "coop_controllers", 0) != 0; port_coopsound = setting("HMBTN_COOPSOUND", "coop_sound", 1) != 0;
    { extern int port_onlinerouter, port_onlinenear, port_onlineping, port_onlinesmooth, port_onlinereport; port_onlinereport = setting("HMBTN_ONLINEREPORT", "online_report", 1) != 0; port_onlinerouter = setting("HMBTN_ONLINEROUTER", "online_router", 1) != 0; port_onlinenear = setting("HMBTN_ONLINENEAR", "online_nearby", 1) != 0; port_onlineping = setting("HMBTN_ONLINEPING", "online_ping", 0) != 0; port_onlinesmooth = setting("HMBTN_ONLINESMOOTH", "online_smooth", 1) != 0; }
    { extern int port_coopnews, port_coopfind, port_coopbump, port_coopgive; port_coopnews = setting("HMBTN_COOPNEWS", "coop_news", 1) != 0; port_coopfind = setting("HMBTN_COOPFIND", "coop_find", 1) != 0; port_coopbump = setting("HMBTN_COOPBUMP", "coop_bump", 1) != 0; port_coopgive = setting("HMBTN_COOPGIVE", "coop_give", 1) != 0; }
    if (!platform_init()) { platform_message("Harvest Moon: Back to Nature", "SDL could not open a window."); return 1; }
    disc_find_file(EXE_NAME, &lba, &size);
    exe = (u8 *)malloc(size + 2048);
    for (i = 0; i < (size + 2047) / 2048; i++) { disc_read_sector(lba + i, sec); memcpy(exe + i * 2048, sec + 24, 2048); }
    _mkdir("memcards");
    card_init("memcards");
    gpu_reset();
    spu_init();
    cd_init();
    timers_init();
    { extern void link_init(void); second_init(); link_init(); }
    timers_watchdog();
    rt_boot(exe, size);
    return 0;
}
