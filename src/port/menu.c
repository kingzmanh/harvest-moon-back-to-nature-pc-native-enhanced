/* The line "Video settings" on top of the window, and the window it opens: each of the
 * new things on its own, so that the game can also be played as it was, and for many a
 * slider for how much of it. Everything works at once and is kept in hmbtn.ini. */
#include <windows.h>
#include <math.h>
#include "tracks.h"
#include "amount.h"
#include "dish.h"
#include <SDL.h>
#include <SDL_syswm.h>
#include "apples.h"
#include "wild.h"
#include "catch.h"
#include "cat.h"
#include "smoke.h"
#include "ship.h"
#include "rainbow.h"
#include "wet.h"
#include "rooms.h"
#include "port.h"
#include "glr.h"
#include "grass.h"
#include "tree.h"
#include "wind.h"
#include "rain.h"
#include "sand.h"
#include "rope.h"
#include "sun.h"
#include "smooth.h"
#include "flats.h"
#include "storm.h"
#include "flowers.h"
#include "snow.h"
#include "water.h"
#include "wings.h"
#include "fish.h"
#include "weeds.h"
#include "crops.h"
#include "moon.h"
#include "lights.h"
#include "fireflies.h"
#include "fireworks.h"
#include "soil.h"
#include "breath.h"
#include "steam.h"
#include "hotspring.h"
#include "blizzard.h"
#include "steps.h"
#include "shooting.h"
#include "mud.h"
#include "indoors.h"
#include "frost.h"
#include "dew.h"
#include "shed.h"
#include "thaw.h"
#include "mill.h"
#include "jump.h"
#include "nature.h"
#include "leaves.h"
#include "seeds.h"
#include "lilies.h"
#include "after.h"
#include "gulls.h"
#include "swallows.h"
#include "critters.h"
#include "stones.h"
#include "fog.h"
#include "menu.h"
#include "second.h"
#include "online.h"
extern int port_coopnews, port_coopfind, port_coopbump, port_coopgive;


#define M_SETTINGS 101
void ini_save(const char *name, int v);
int platform_full(int change);      /* full screen or not; 1: the other way round */
static HWND game, win; static HMENU bar;

/* ------------------------------------------------------------ what there is */
enum { SWITCH, SCALE, FULL, SLIDER_ONLY, CHOICE, ACTION }; static int always = 1;
typedef struct { const char *text, *hint; int *v; const char *name; int amt; int *need; int kind, usual; const char *const *names; } row_t;      /* usual: 0 and what is on otherwise */
#define ON(v, name) &v, name, -1, 0, SWITCH, 1
#define OFF(v, name) &v, name, -1, 0, SWITCH, 0
#define SLIDE(v, name, k) &v, name, k, 0, SWITCH, 1
#define NEEDS(v, name, k, n) &v, name, k, &n, SWITCH, 1
static const char *const COATS[] = { "Orange", "Black, white", "Grey", "Three colours", 0 }, *const SHAPES[] = { "Like the dog", "Smooth 3D", 0 }, *const VIEWS[] = { "Left, right", "Top, bottom", "Two windows", 0 }, *const PADS_[] = { "As they are", "Swapped", 0 };       /* a CHOICE: one button for each */
static const row_t PICTURE[] = {
    { "Resolution", "F3", 0, "scale", -1, 0, SCALE, 4 },
    { "Widescreen", "F2", ON(port_widescreen, "widescreen") },
    { "60 pictures a second", "Off: 30, as on the console", ON(port_sixty, "sixty_pictures") },
    { "Full screen", "Alt + Enter", 0, "fullscreen", -1, 0, FULL, 0 },
}, PLANTS[] = {
    { "Grass", 0, ON(port_grass, "grass") },
    { "Flowers", 0, ON(port_flowers, "flowers") },
    { "Trees", 0, ON(port_trees, "trees") },
    { "Falling petals and leaves", "Spring and autumn", NEEDS(port_leaves, "falling_leaves", AM_LEAVES, port_trees) },
    { "Dandelions and their flying seeds", "Slider: how many seeds", NEEDS(port_seeds, "dandelion_seeds", AM_SEEDS, port_flowers) },
    { "Water lilies and reeds", "In the lake; slider: how many", NEEDS(port_lilies, "water_plants", AM_LILIES, port_water) },
    { "Wind", "How strongly grass, trees and rain move", &port_wind, "wind", 1000, 0, SWITCH, 100 },
    { "Crops", 0, ON(port_crops, "crops") },
    { "Hoed soil with real furrows", 0, ON(port_soil, "farm_soil") },
    { "Weeds on the field", 0, ON(port_weeds, "weeds") },
    { "Stones on the field", 0, ON(port_stones, "stones") },
    { "Branches, logs and stumps", 0, ON(port_wood, "wood") },
    { "Apples under the tree", 0, ON(port_apples, "apples") },
    { "Wild plants and mushrooms to pick", 0, ON(port_wild, "wild_things") },
}, WEATHERS[] = {
    { "Rain", 0, SLIDE(port_rain, "rain", AM_RAIN) },
    { "Wet ground on the morning after rain", 0, NEEDS(port_wet, "wet_mornings", -1, port_rain) },
    { "Water drops after rain", "Slider: how many", NEEDS(port_raindrops, "rain_drops", AM_RAINDROPS, port_wet) },
    { "Speed of the drops after rain", "Slider: how fast", &always, "rain_drops_speed", AM_RAINDROPSPEED, &port_raindrops, SLIDER_ONLY, 1 },
    { "Rainbow", "Some mornings after rain", SLIDE(port_rainbow, "rainbow", AM_RAINBOW) },
    { "Storm with lightning", "Slider: how bright the lightning is", NEEDS(port_storm, "storm", AM_LIGHTNING, port_rain) },
    { "What a storm leaves behind", "Twigs, leaves, shells, seaweed; slider: how much", SLIDE(port_after, "after_storm", AM_AFTER) },
    { "Screen shaking in storms", 0, OFF(port_shake, "storm_shake") },
    { "Weather seen from indoors", "Drops on the windows, lightning on the floor", ON(port_indoors, "weather_indoors") },
    { "Morning fog", 0, SLIDE(port_fog, "fog", AM_FOG) },
    { "Morning dew", "Spring and summer", SLIDE(port_dew, "dew", AM_DEW) },
    { "Morning frost", "Late autumn and winter", SLIDE(port_frost, "frost", AM_FROST) },
    { "Snow", "Slider: how thickly it falls", SLIDE(port_snow, "snow", AM_SNOWFALL) },
    { "Animal tracks in the snow", "Slider: how many old trails", NEEDS(port_tracks, "animal_tracks", AM_TRACKS, port_snow) },
    { "Blizzard", 0, NEEDS(port_blizzard, "blizzard", AM_BLIZZARD, port_snow) },
    { "Snow that melts on clear days", "Slider: how fast", NEEDS(port_thaw, "snow_melts", AM_THAW, port_snow) },
    { "Water drops from the melting snow", "Slider: how many", NEEDS(port_drops, "snow_drops", AM_DROPS, port_thaw) },
    { "Speed of the drops from the snow", "Slider: how fast", &always, "snow_drops_speed", AM_DROPSPEED, &port_drops, SLIDER_ONLY, 1 },
    { "Snow that slides from the trees", "Slider: how often", NEEDS(port_shed, "tree_snow", AM_SHED, port_snow) },
}, WATERS[] = {
    { "Water", "River, ponds, lake, sea and waterfalls", ON(port_water, "water") },
    { "Stars and moon in the water", 0, NEEDS(port_nightsky, "night_sky", -1, port_water) },
    { "Fish", 0, NEEDS(port_fish, "fish", -1, port_water) },
    { "Fish that jump", "Slider: how often", NEEDS(port_jump, "jumping_fish", AM_JUMP, port_fish) },
    { "The fish that he catches", 0, ON(port_catch, "caught_fish") },
    { "The angler's lamp glows", "Softly, at night and in dark places", NEEDS(port_lamp, "angler_light", -1, port_catch) },
    { "Splash and rings at the fishing line", 0, NEEDS(port_cast, "line_splash", -1, port_water) },
    { "Ice along the banks in winter", "Slider: how wide", NEEDS(port_ice, "river_ice", AM_ICE, port_water) },
    { "Water mill", "Wet wood, dripping boards, splashes", ON(port_mill, "water_mill") },
    { "The ship at the beach rocks", "Slider: how much", SLIDE(port_ship, "rocking_ship", AM_SHIP) },
    { "Steam over the hot spring", 0, SLIDE(port_hotspring, "hot_spring", AM_HOTSPRING) },
}, LIGHT[] = {
    { "Sun and shadows", "Slider: how dark the shadows are", SLIDE(port_sun, "sun", AM_SHADOWS) },
    { "Real shadows for people and animals", 0, NEEDS(port_flats, "real_shadows", -1, port_sun) },
    { "Cloud shadows", 0, NEEDS(port_clouds, "cloud_shadows", AM_CLOUDS, port_sun) },
    { "Moonlight", "Some nights", NEEDS(port_moon, "moonlight", AM_MOON, port_sun) },
    { "Lamps, lit windows and the bonfire", "At night", SLIDE(port_lights, "night_lights", AM_LAMPS) },
    { "Light and shadows indoors", 0, SLIDE(port_rooms, "room_light", AM_ROOMS) },
    { "Shooting stars", "Clear nights", ON(port_shooting, "shooting_stars") },
    { "Fireworks", 0, ON(port_fireworks, "fireworks") },
}, ANIMALS[] = {
    { "Butterflies", 0, SLIDE(port_butterflies, "butterflies", AM_BUTTERFLIES) },
    { "Birds", 0, SLIDE(port_birds, "birds", AM_BIRDS) },
    { "Seagulls", 0, ON(port_gulls, "seagulls") },
    { "Swallows", "Spring to early autumn; slider: how many", SLIDE(port_swallows, "swallows", AM_SWALLOWS) },
    { "Small animals", "Rabbits, squirrels, frogs, ducks and more", SLIDE(port_critters, "small_animals", AM_CRITTERS) },
    { "Fireflies", "Summer nights by the water", SLIDE(port_fireflies, "fireflies", AM_FIREFLIES) },
    { "The cat", "On the farm; her bowl is by the house door", ON(port_cat, "cat") },
    { "The cat plays", "Hunts butterflies and pounces in the grass", &port_catplays, "cat_plays", -1, &port_cat },
    { "The cat and the dog", "They play and nap together; slider: how often", NEEDS(port_catdog, "cat_and_dog", AM_PALS, port_cat) },
    { "The cat comes into the house", "Evenings, rain and snow, once she trusts you", &port_cathouse, "cat_house", -1, &port_cat },
    { "Cat basket", "A bed for her, sold by Gotz", &port_catbasket, "cat_basket", -1, &port_cathouse },
    { "Food bowl in the house", "Comes with the cat basket", &port_catinner, "cat_inner_bowl", -1, &port_cathouse },
    { "Colour of the cat", 0, &port_catcoat, "cat_colour", -1, &port_cat, CHOICE, 0, COATS },
    { "Shape of the cat", 0, &port_catshape, "cat_shape", -1, &port_cat, CHOICE, 0, SHAPES },
}, DETAILS[] = {
    { "Muddy footprints", 0, ON(port_mud, "muddy_footprints") },
    { "Beach sand with footprints", 0, ON(port_sand, "sand") },
    { "Ropes on the beach", "Spring and autumn", NEEDS(port_ropes, "beach_ropes", -1, port_sand) },
    { "Smoke from the chimneys", 0, SLIDE(port_smoke, "chimney_smoke", AM_SMOKE) },
    { "Steam from the stove", "When he cooks", ON(port_steam, "kitchen_steam") },
    { "Steam from hot food", "What he has just cooked", SLIDE(port_dish, "food_steam", AM_FOOD) },
    { "Breath in the cold", "Winter", ON(port_breath, "winter_breath") },
}, COOP[] = {
    { "Play with a second player", "On this farm, each with an own bag", &port_coop, "coop", -1, &port_first, SWITCH, 0 },
    { "The screen", 0, &port_coopview, "coop_screen", -1, &port_first, CHOICE, 0, VIEWS },
    { "Controllers", "Only one: player two has it, player one the keys", &port_cooppads, "coop_controllers", -1, &port_first, CHOICE, 0, PADS_ },
    { "Sounds of player two's game", "Its music is off, it would play twice", &port_coopsound, "coop_sound", -1, &port_first, SWITCH, 1 },
    { "What the other one picks up", "In a small window, wherever you are", ON(port_coopnews, "coop_news") },
    { "Show both of you on the map", "Press select: the map shows where each of you is", ON(port_coopfind, "coop_find") },
    { "Bump into each other", "Who keeps pushing for a second gets through", ON(port_coopbump, "coop_bump") },
    { "Give each other things", "Hold it, face the other one, press cross", ON(port_coopgive, "coop_give") },
}, ONLINE[] = {         /* an ACTION: what it says and does is in online.c, usual says which one it is */
#define ACT(name, id) { "", 0, 0, name, -1, 0, ACTION, id }
    ACT("online_invite", ON_INVITE), ACT("online_code", ON_CODE), ACT("online_reply", ON_REPLY), ACT("online_asks", ON_ASKS),
    ACT("online_join", ON_JOIN), ACT("online_mine", ON_MINE), ACT("online_near1", ON_NEAR1), ACT("online_near2", ON_NEAR2), ACT("online_near3", ON_NEAR3),
    { "Find each other nearby", "Same home network, Radmin VPN and the like", ON(port_onlinenear, "online_nearby") },
    { "Ask my router to let the friend in", "When you invite; it is closed again afterwards", ON(port_onlinerouter, "online_router") },
    { "Smooth movement of the other player", "When what he does comes at uneven times", ON(port_onlinesmooth, "online_smooth") },
    { "Show the ping", "Small, at the bottom of the picture", OFF(port_onlineping, "online_ping") },
    { "Connection report", "online_report.txt beside the game: numbers, no addresses", ON(port_onlinereport, "online_report") },
}, SOUNDS[] = {
    { "Nature", "Birds, crickets, frogs and the river", SLIDE(port_nature, "nature_sounds", VOL_NATURE) },
    { "Footsteps", "Slider: also in snow and sand", SLIDE(port_steps, "footsteps", VOL_STEPS) },
    { "Thunder", 0, SLIDE(sound_thunder, "thunder_sound", VOL_THUNDER) },
    { "Blizzard wind", 0, SLIDE(sound_blizzard, "blizzard_sound", VOL_BLIZZARD) },
    { "Rain, thunder and wind heard indoors", 0, &sound_indoors, "indoors_sound", VOL_INDOORS, &port_indoors, SWITCH, 0 },
    { "Water mill", 0, &sound_mill, "mill_sound", VOL_MILL, &port_mill, SWITCH, 0 },
    { "Snow falling from the trees", 0, &sound_shed, "tree_snow_sound", VOL_SHED, &port_shed, SWITCH, 0 },
    { "Splash of the fish that jump", 0, NEEDS(sound_jump, "fish_splash_sound", VOL_JUMP, port_jump) },
    { "The cat", "Meows and purrs", NEEDS(sound_cat, "cat_sound", VOL_CAT, port_cat) },
};
#define PAGE(name, list) { name, list, sizeof list / sizeof *list }
static const struct { const char *name; const row_t *row; int n; } PAGES[] = { PAGE("Picture", PICTURE), PAGE("Plants", PLANTS), PAGE("Weather", WEATHERS), PAGE("Water", WATERS), PAGE("Light", LIGHT), PAGE("Animals", ANIMALS), PAGE("Details", DETAILS), PAGE("Sounds", SOUNDS), PAGE("Co-op", COOP), PAGE("Online", ONLINE) };
#define NPAGE (int)(sizeof PAGES / sizeof *PAGES)
static int kept[NPAGE][24];         /* what "on" is: 2 for grass = 2 in hmbtn.ini, the wind's percent */

/* what both players must have alike: the weather, the animals and what else moves about by itself. On a friend's farm his count */
static int alike(int p, const row_t *r) {
    static const char *const MORE[] = { "falling_leaves", "dandelion_seeds", "wind", "fish", "jumping_fish" }; int i; if (r->kind == ACTION || r->kind == SCALE || r->kind == FULL || r->v == &port_shake) return 0;
    if (PAGES[p].row == WEATHERS || PAGES[p].row == ANIMALS) return 1; for (i = 0; i < 5; i++) if (!strcmp(r->name, MORE[i])) return 1; return 0;
}
static int many(const row_t *r) { int n = 0; while (r->names[n]) n++; return n; }
static int is_on(const row_t *r) { return r->kind == ACTION ? 1 : r->kind == FULL ? platform_full(0) : r->kind == SCALE || r->kind == CHOICE ? 1 : *r->v != 0; }
static int page_of(const row_t *r) { int p; for (p = 0; p < NPAGE; p++) if (r >= PAGES[p].row && r < PAGES[p].row + PAGES[p].n) return p; return 0; }
static int usable(const row_t *r) { if (r->kind == ACTION) { online_row_t o; online_row(r->usual, &o); return o.usable; } if (online_guest() && alike(page_of(r), r)) return 0; if (r->v == &port_coop && online_on()) return 0;
    return r->kind == FULL || (gpu_gl && (!r->need || *r->need) && (r->kind != SLIDER_ONLY || (r->need == &port_raindrops ? port_wet : port_thaw))); }
static int *slide_of(int p, int i) { const row_t *r = &PAGES[p].row[i]; return r->amt < 0 ? 0 : r->amt == 1000 ? &kept[p][i] : &port_amount[r->amt]; }
static int most_of(const row_t *r) { return r->amt == 1000 ? 200 : amount_most(r->amt); }
static int usual_of(const row_t *r) { return r->amt == 1000 ? 100 : amount_usual(r->amt); }
static void repaint(void) { if (win) InvalidateRect(win, 0, 0); }
static int own_v[NPAGE][24][2], own_kept;
int menu_rules(int *to, int most) { int p, i, n = 0; for (p = 0; p < NPAGE; p++) for (i = 0; i < PAGES[p].n; i++) { const row_t *r = &PAGES[p].row[i]; int *a; if (!alike(p, r) || n + 2 > most) continue; a = slide_of(p, i); to[n++] = *r->v; to[n++] = a && r->amt != 1000 ? *a : 0; } return n; }
void menu_rules_set(const int *v, int n) {
    int p, i, k = 0; for (p = 0; p < NPAGE; p++) for (i = 0; i < PAGES[p].n; i++) {
        const row_t *r = &PAGES[p].row[i]; int *a, x, y; if (!alike(p, r)) continue; a = r->amt == 1000 ? 0 : slide_of(p, i); if (!own_kept) { own_v[p][i][0] = *r->v; own_v[p][i][1] = a ? *a : 0; }
        if (k + 2 > n) continue; x = v[k++]; y = v[k++]; *r->v = x < 0 ? 0 : r->amt == 1000 ? (x > 200 ? 200 : x) : r->kind == CHOICE ? (x >= many(r) ? 0 : x) : x > 2 ? 2 : x; if (a) *a = y < 0 ? 0 : y > most_of(r) ? most_of(r) : y;
    } always = 1; own_kept = 1; repaint();
}
void menu_rules_back(void) { int p, i; if (!own_kept) return; own_kept = 0; for (p = 0; p < NPAGE; p++) for (i = 0; i < PAGES[p].n; i++) { const row_t *r = &PAGES[p].row[i]; int *a; if (!alike(p, r)) continue; *r->v = own_v[p][i][0]; if (r->amt != 1000 && (a = slide_of(p, i))) *a = own_v[p][i][1]; } repaint(); }
void menu_again(void) { repaint(); }
static void set_scale(int s) { if (!gpu_gl) return; glr_want_scale = s; ini_save("scale", s); repaint(); }
static void pick(const row_t *r, int k) { if (!usable(r) || k < 0 || k >= many(r)) return; *r->v = k; ini_save(r->name, k); repaint(); }
static void flip(int p, int i) {
    const row_t *r = &PAGES[p].row[i]; if (!usable(r) || r->kind == SLIDER_ONLY) return;
    if (r->kind == CHOICE) { pick(r, (*r->v + 1) % many(r)); return; }
    if (r->kind == ACTION) { online_press(r->usual, 0); repaint(); return; }
    if (r->kind == FULL) ini_save(r->name, platform_full(1)); else if (r->kind == SCALE) { set_scale(glr_want_scale == 1 ? 2 : glr_want_scale == 2 ? 4 : 1); return; }
    else { *r->v = *r->v ? 0 : kept[p][i] ? kept[p][i] : 1; ini_save(r->name, *r->v); }
    repaint();
}
static void slide(int p, int i, int v, int save) {      /* moving the slider of a thing that is off turns it on */
    const row_t *r = &PAGES[p].row[i]; int *a = slide_of(p, i), most; if (!a || !usable(r)) return;
    most = most_of(r); v = v < 0 ? 0 : v > most ? most : v; if (r->amt == 1000 && v < 5) v = 5;
    if (*a != v || !*r->v) { *a = v; if (r->amt == 1000) *r->v = v; else if (!*r->v) { *r->v = kept[p][i] ? kept[p][i] : 1; ini_save(r->name, *r->v); } repaint(); }
    if (save) ini_save(r->amt == 1000 ? r->name : amount_name(r->amt), v);
}
static void page_usual(int p) {
    int i; for (i = 0; i < PAGES[p].n; i++) {
        const row_t *r = &PAGES[p].row[i]; if (r->kind == FULL || r->kind == ACTION || !gpu_gl || (online_guest() && alike(p, r))) continue; if (r->kind == SCALE) { set_scale(r->usual); continue; }
        if (r->amt == 1000) kept[p][i] = 100; else { if (r->usual) kept[p][i] = r->usual; if (r->amt >= 0 && port_amount[r->amt] != amount_usual(r->amt)) { port_amount[r->amt] = amount_usual(r->amt); ini_save(amount_name(r->amt), port_amount[r->amt]); } }
        if (*r->v != r->usual) { *r->v = r->usual; ini_save(r->name, r->usual); }
    }
    repaint();
}

/* ------------------------------------------------------------ drawing: shapes by hand with soft edges, text by Windows */
#define WIDE 840
#define SIDE 176
#define TOP  62
#define FOOT 58
#define ROW  47
#define RGB_(x) (((x) & 0xFF) << 16 | ((x) & 0xFF00) | (x) >> 16 & 0xFF)       /* 0xRRGGBB for GDI */
enum { C_BACK = 0x1F2421, C_SIDE = 0x181C1A, C_ROW = 0x272D29, C_LINE = 0x39423C, C_TEXT = 0xECEFEA, C_DIM = 0x9BA69E, C_OFF = 0x626C65, C_ON = 0x6FBF73, C_KNOB = 0xF6F8F5, C_TRACK = 0x465049 };
static float K = 1; static int page, at_row = 0, over_row = -1, keys, drag = -1, moving, scroll, high = 690; static POINT grab;
static HDC mem; static HBITMAP bmp; static u32 *dots; static int bw, bh; static HFONT font[3];
static int S(float v) { return (int)(v * K + 0.5f); }

static void round_(float x, float y, float w, float h, float r, u32 c) {
    int i, j, x0, x1, y0, y1; x *= K; y *= K; w *= K; h *= K; r *= K; GdiFlush();
    x0 = (int)x; y0 = (int)y; x1 = (int)(x + w) + 1; y1 = (int)(y + h) + 1; if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > bw) x1 = bw; if (y1 > bh) y1 = bh;
    for (j = y0; j < y1; j++) for (i = x0; i < x1; i++) {
        float dx = fabsf(i + 0.5f - x - w / 2) - w / 2 + r, dy = fabsf(j + 0.5f - y - h / 2) - h / 2 + r, d = hypotf(dx > 0 ? dx : 0, dy > 0 ? dy : 0) + fminf(fmaxf(dx, dy), 0) - r, a = 0.5f - d; u32 *p = &dots[j * bw + i], o = 0; int k;
        if (a <= 0) continue; if (a > 1) a = 1;
        for (k = 0; k < 24; k += 8) { float was = (float)(*p >> k & 255); o |= (u32)(was + ((c >> k & 255) - was) * a + 0.5f) << k; } *p = o;
    }
}
static void text(float x, float y, float w, float h, const char *s, int f, u32 c, UINT how) {
    RECT r = { S(x), S(y), S(x + w), S(y + h) }; SelectObject(mem, font[f]); SetTextColor(mem, RGB_(c)); SetBkMode(mem, TRANSPARENT); DrawTextA(mem, s, -1, &r, how | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
}
#define X_SWITCH (WIDE - 24 - 14 - 42.0f)
#define X_VALUE  (X_SWITCH - 14 - 48.0f)
#define W_CHOICE 107
#define X_CHOICE(n) (X_SWITCH + 45 - (n) * W_CHOICE)
#define X_ACT(k) (X_SWITCH + 45 - W_CHOICE * ((k) + 1))
#define SLIDER   176.0f
#define X_SLIDE  (X_VALUE - 10 - SLIDER)
static float row_y(int i) { return TOP + i * (float)ROW - scroll; }
static float room(void) { return bh / K - TOP - FOOT; }
static int far_down(void) { float d = PAGES[page].n * ROW - room(); return d > 0 ? (int)(d + 0.99f) : 0; }
static void draw(void) {
    float h = bh / K; int i, card = gpu_gl != 0; char t[32];
    round_(-2, -2, WIDE + 4, h + 4, 0, C_BACK);
    for (i = 0; i < PAGES[page].n; i++) {
        const row_t *r = &PAGES[page].row[i]; float y = row_y(i), m = y + (ROW - 5) / 2.0f; int on = is_on(r), ok = usable(r), *a = slide_of(page, i); u32 c = !ok ? C_OFF : on ? C_TEXT : C_DIM;
        online_row_t o; char *no = 0; if (y > h || y < -ROW) continue; if (r->kind == ACTION) { online_row(r->usual, &o); if ((no = strchr(o.button, '|'))) *no++ = 0; }
        round_(SIDE + 20, y, WIDE - SIDE - 44, ROW - 5, 8, over_row == i && ok ? 0x2E3530 : C_ROW);
        if (keys && at_row == i) { round_(SIDE + 20, y, 3.5f, ROW - 5, 1.7f, C_ON); }
        { float w = (a ? X_SLIDE : r->kind == ACTION ? X_ACT(no ? 1 : 0) : r->kind == CHOICE ? X_CHOICE(many(r)) : X_SWITCH) - SIDE - 48; const char *hint = r->kind == ACTION ? (o.hint[0] ? o.hint : 0) : online_guest() && alike(page, r) ? "As on the farm of player one" : r->v == &port_coop && online_on() ? "Not while you play online" : !card && r->kind != FULL ? "Needs a graphics card with OpenGL 4.5" : r->need && !*r->need ? r->need == &port_first ? "In the window of player one" : r->need == &port_sun ? "Needs Sun and shadows" : r->need == &port_water ? "Needs the new water" : r->need == &port_rain ? "Needs the new rain" : r->need == &port_snow ? "Needs the new snow" : r->need == &port_trees ? "Needs the new trees" : r->need == &port_cat ? "Needs the cat" : r->need == &port_thaw ? "Needs the melting snow" : r->need == &port_drops || r->need == &port_raindrops ? "Needs the water drops" : r->need == &port_wet ? "Needs the wet ground" : r->need == &port_indoors ? "Needs Weather seen from indoors" : r->need == &port_mill ? "Needs the Water mill in Water" : r->need == &port_flowers ? "Needs the flowers" : r->need == &port_fish ? "Needs the fish" : r->need == &port_jump ? "Needs Fish that jump" : r->need == &port_catch ? "Needs the new look of the caught fish" : r->need == &port_cathouse ? "Needs the cat in the house" : "Needs Snow that slides from the trees" : r->hint;
          if (hint) { text(SIDE + 34, y + 2, w, 21, r->kind == ACTION ? o.text : r->text, 0, c, DT_LEFT); text(SIDE + 34, y + 20, w, 20, hint, 1, ok ? C_DIM : C_OFF, DT_LEFT); } else text(SIDE + 34, y, w, ROW - 5, r->kind == ACTION ? o.text : r->text, 0, c, DT_LEFT); }
        if (r->kind == ACTION) { int k; for (k = no ? 1 : 0; k >= 0; k--) { float x = X_ACT(k); int main_ = ok && k == (no ? 1 : 0); round_(x, m - 14, W_CHOICE - 3, 28, 7, !ok ? 0x323A35 : main_ ? C_ON : C_TRACK); text(x, m - 14, W_CHOICE - 3, 28, no && !k ? no : o.button, 0, main_ ? 0x10240F : ok ? C_TEXT : C_OFF, DT_CENTER); } continue; }        /* two: Let in, No */
        if (r->kind == SCALE) { static const int many[3] = { 1, 2, 4 }; int k; for (k = 0; k < 3; k++) { float x = X_SWITCH + 42 - 174 + k * 59; int me = card && glr_want_scale == many[k]; round_(x, m - 14, 56, 28, 7, me ? C_ON : C_TRACK); sprintf(t, "%dx", many[k]); text(x, m - 14, 56, 28, t, 0, me ? 0x10240F : C_TEXT, DT_CENTER); } continue; }
        if (r->kind == CHOICE) { int k, n = many(r); for (k = 0; k < n; k++) { float x = X_CHOICE(n) + k * W_CHOICE; int me = *r->v == k; round_(x, m - 14, W_CHOICE - 3, 28, 7, !ok ? 0x323A35 : me ? C_ON : C_TRACK); text(x, m - 14, W_CHOICE - 3, 28, r->names[k], 0, me && ok ? 0x10240F : ok ? C_TEXT : me ? C_DIM : C_OFF, DT_CENTER); } continue; }
        if (a) {
            int most = most_of(r); float f = (float)*a / most, x = X_SLIDE; u32 cc = ok && on ? C_ON : 0x59645C;
            round_(x, m - 2, SLIDER, 4, 2, C_TRACK); round_(x + SLIDER * usual_of(r) / most - 1, m - 7, 2, 14, 1, C_TRACK); round_(x, m - 2, SLIDER * f, 4, 2, cc); round_(x + SLIDER * f - 8, m - 8, 16, 16, 8, ok && on ? C_KNOB : 0x8A948D);
            sprintf(t, "%d%%", *a); text(X_VALUE, y, 48, ROW - 5, t, 0, ok && on ? C_TEXT : C_OFF, DT_RIGHT);
        }
        if (r->kind == SLIDER_ONLY) continue;
        round_(X_SWITCH, m - 11, 42, 22, 11, on && ok ? C_ON : C_TRACK); round_(X_SWITCH + (on ? 23 : 3), m - 8, 16, 16, 8, ok ? C_KNOB : 0x8A948D);
    }
    round_(SIDE - 1, -2, WIDE, TOP + 2 - 6, 0, C_BACK); round_(SIDE - 1, h - FOOT, WIDE, FOOT + 4, 0, C_BACK);
    if (far_down()) { float r = room(), all = r + far_down(); round_(WIDE - 14, TOP, 4, r - 5, 2, C_ROW); round_(WIDE - 14, TOP + (r - 5) * scroll / all, 4, (r - 5) * r / all, 2, C_TRACK); }
    text(SIDE + 22, 14, 300, 34, PAGES[page].name, 2, C_TEXT, DT_LEFT);
    round_(WIDE - 24 - 150, h - 45, 150, 32, 8, C_ROW); text(WIDE - 24 - 150, h - 45, 150, 32, "Reset this page", 0, C_TEXT, DT_CENTER);
    round_(-2, -2, SIDE + 2, h + 4, 0, C_SIDE);
    for (i = 0; i < NPAGE; i++) { float y = 16 + i * 41; if (i == page) { round_(10, y, SIDE - 20, 36, 8, C_LINE); } text(26, y, SIDE - 40, 36, PAGES[i].name, 0, i == page ? C_TEXT : C_DIM, DT_LEFT); }
    GdiFlush();
}
static void sheet(int w, int h) {
    BITMAPINFO b; int i; static const int size[3] = { 16, 13, 24 }; if (bmp && w == bw && h == bh) return;
    if (!mem) mem = CreateCompatibleDC(0);
    memset(&b, 0, sizeof b); b.bmiHeader.biSize = sizeof b.bmiHeader; b.bmiHeader.biWidth = w; b.bmiHeader.biHeight = -h; b.bmiHeader.biPlanes = 1; b.bmiHeader.biBitCount = 32;
    { HBITMAP n = CreateDIBSection(mem, &b, DIB_RGB_COLORS, (void **)&dots, 0, 0); SelectObject(mem, n); if (bmp) DeleteObject(bmp); bmp = n; bw = w; bh = h; }
    for (i = 0; i < 3; i++) { if (font[i]) { SelectObject(mem, GetStockObject(SYSTEM_FONT)); DeleteObject(font[i]); } font[i] = CreateFontA(-S((float)size[i]), 0, 0, 0, i == 2 ? 600 : 400, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI"); }
}

/* ------------------------------------------------------------ mouse and keys */
static void go_page(int p) { page = (p + NPAGE) % NPAGE; at_row = 0; scroll = 0; over_row = -1; repaint(); }
static void see_row(void) { float y = at_row * (float)ROW; if (y < scroll) scroll = (int)y; if (y + ROW > scroll + room()) scroll = (int)(y + ROW - room()); }
static int row_at(float x, float y) { int i = (int)floorf((y - TOP + scroll) / ROW); return x > SIDE + 20 && x < WIDE - 24 && y > TOP && y < bh / K - FOOT && i >= 0 && i < PAGES[page].n ? i : -1; }
static void to_mouse(float x, int save) { const row_t *r = &PAGES[page].row[drag]; int most = most_of(r), v = (int)(floorf((x - X_SLIDE) / SLIDER * most / 5 + 0.5f) * 5); slide(page, drag, v, save); }
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    float x = (short)LOWORD(lp) / K, y = (short)HIWORD(lp) / K; int i;
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: { PAINTSTRUCT ps; HDC d = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r); sheet(r.right, r.bottom); if (scroll > far_down()) scroll = far_down(); draw(); BitBlt(d, 0, 0, bw, bh, mem, 0, 0, SRCCOPY); EndPaint(h, &ps); return 0; }
    case WM_NCLBUTTONDOWN: if (wp == HTCAPTION) { RECT r; GetWindowRect(h, &r); GetCursorPos(&grab); grab.x -= r.left; grab.y -= r.top; moving = 1; SetForegroundWindow(h); SetCapture(h); return 0; } break;       /* Windows' own way of moving it would stop the game */
    case WM_LBUTTONDOWN:
        keys = 0; if (x < SIDE) { i = (int)floorf((y - 16) / 41); if (i >= 0 && i < NPAGE) go_page(i); return 0; }
        if (y > bh / K - FOOT) { if (x > WIDE - 174 && x < WIDE - 24 && y > bh / K - 45 && y < bh / K - 13) page_usual(page); return 0; }
        if ((i = row_at(x, y)) < 0) return 0;
        at_row = i;
        if (PAGES[page].row[i].kind == SCALE) { int k = (int)floorf((x - (X_SWITCH + 42 - 174)) / 59); if (k >= 0 && k < 3) set_scale(1 << k); return 0; }
        if (PAGES[page].row[i].kind == ACTION) { online_row_t o; online_row(PAGES[page].row[i].usual, &o); if (x >= X_ACT(strchr(o.button, '|') ? 1 : 0)) { online_press(PAGES[page].row[i].usual, strchr(o.button, '|') && x >= X_ACT(0)); repaint(); } return 0; }
        if (PAGES[page].row[i].kind == CHOICE) { const row_t *r = &PAGES[page].row[i]; if (x >= X_CHOICE(many(r))) pick(r, (int)((x - X_CHOICE(many(r))) / W_CHOICE)); return 0; }
        if (slide_of(page, i) && x > X_SLIDE - 12 && x < X_VALUE + 48) { if (x < X_SLIDE + SLIDER + 10 && usable(&PAGES[page].row[i])) { drag = i; SetCapture(h); to_mouse(x, 0); } return 0; }
        flip(page, i); return 0;
    case WM_MOUSEMOVE:
        if (moving) { POINT p; GetCursorPos(&p); SetWindowPos(h, 0, p.x - grab.x, p.y - grab.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE); return 0; }
        if (drag >= 0) { to_mouse(x, 0); return 0; }
        i = row_at(x, y); if (i != over_row) { TRACKMOUSEEVENT t = { sizeof t, TME_LEAVE, h, 0 }; over_row = i; TrackMouseEvent(&t); repaint(); } return 0;
    case WM_MOUSELEAVE: over_row = -1; repaint(); return 0;
    case WM_LBUTTONUP: if (drag >= 0) { to_mouse(x, 1); drag = -1; } moving = 0; ReleaseCapture(); return 0;
    case WM_CAPTURECHANGED: if (drag >= 0) { slide(page, drag, *slide_of(page, drag), 1); drag = -1; } moving = 0; return 0;
    case WM_MOUSEWHEEL: scroll -= (short)HIWORD(wp) * ROW / 120; if (scroll > far_down()) scroll = far_down(); if (scroll < 0) scroll = 0; over_row = -1; repaint(); return 0;
    case WM_KEYDOWN: { int *a = slide_of(page, at_row), n = PAGES[page].n;
        if (wp == VK_ESCAPE || wp == VK_F1) { DestroyWindow(h); return 0; }
        if (wp == VK_F2) menu_widescreen(); else if (wp == VK_F3) menu_next_scale(); else if (wp == VK_TAB) go_page(page + (GetKeyState(VK_SHIFT) < 0 ? -1 : 1)); else if (wp == VK_NEXT) go_page(page + 1); else if (wp == VK_PRIOR) go_page(page - 1);
        else if (wp == VK_DOWN) at_row = (at_row + (keys ? 1 : 0)) % n; else if (wp == VK_UP) at_row = (at_row + n - 1) % n;
        else if ((wp == VK_LEFT || wp == VK_RIGHT) && PAGES[page].row[at_row].kind == CHOICE) { const row_t *r = &PAGES[page].row[at_row]; pick(r, *r->v + (wp == VK_LEFT ? -1 : 1)); }
        else if ((wp == VK_LEFT || wp == VK_RIGHT) && a) slide(page, at_row, *a + (wp == VK_LEFT ? -5 : 5), 1);
        else if (wp == VK_SPACE || wp == VK_RETURN) { if (!(lp & 1 << 30)) flip(page, at_row); } else break;
        keys = 1; see_row(); repaint(); return 0; }
    case WM_SYSKEYDOWN: if (wp == VK_RETURN) { platform_full(1); repaint(); return 0; } break;
    case WM_DPICHANGED: { const RECT *r = (const RECT *)lp; K = LOWORD(wp) / 96.0f; bw = 0; SetWindowPos(h, 0, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE); repaint(); return 0; }
    case WM_DESTROY: win = 0; drag = -1; moving = 0; over_row = -1; return 0;
    }
    return DefWindowProcA(h, m, wp, lp);
}
void menu_settings(void) {          /* F1 and the line on top; again: away with it */
    static int known; RECT r = { 0, 0, WIDE, 0 }, g; MONITORINFO mi = { sizeof mi }; const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU; HMODULE u = GetModuleHandleA("user32"), dw; int x, y, w, h;
    UINT (WINAPI *dpi)(HWND) = (void *)GetProcAddress(u, "GetDpiForWindow"); BOOL (WINAPI *fit)(RECT *, DWORD, BOOL, DWORD, UINT) = (void *)GetProcAddress(u, "AdjustWindowRectExForDpi");
    if (win) { DestroyWindow(win); return; }
    if (!game) return;
    if (!known) { WNDCLASSA c; memset(&c, 0, sizeof c); c.lpfnWndProc = proc; c.hInstance = GetModuleHandleA(0); c.lpszClassName = "hmbtn_settings"; c.hCursor = LoadCursorA(0, (LPCSTR)IDC_ARROW); c.hIcon = (HICON)SendMessageA(game, WM_GETICON, ICON_BIG, 0); RegisterClassA(&c); known = 1; }
    K = dpi && dpi(game) ? dpi(game) / 96.0f : 1; GetMonitorInfoA(MonitorFromWindow(game, MONITOR_DEFAULTTONEAREST), &mi); GetWindowRect(game, &g);
    r.right = S(WIDE); r.bottom = S((float)high); if (fit) fit(&r, style, 0, 0, (UINT)(K * 96 + 0.5f)); else AdjustWindowRect(&r, style, 0);
    w = r.right - r.left; h = r.bottom - r.top; if (h > mi.rcWork.bottom - mi.rcWork.top) h = mi.rcWork.bottom - mi.rcWork.top;
    x = (g.left + g.right - w) / 2; y = (g.top + g.bottom - h) / 2; if (x + w > mi.rcWork.right) x = mi.rcWork.right - w; if (y + h > mi.rcWork.bottom) y = mi.rcWork.bottom - h; if (x < mi.rcWork.left) x = mi.rcWork.left; if (y < mi.rcWork.top) y = mi.rcWork.top;
    win = CreateWindowExA(0, "hmbtn_settings", "Video settings", style, x, y, w, h, game, 0, GetModuleHandleA(0), 0); if (!win) { rt_log("settings: no window (%lu)\n", GetLastError()); return; }
    if ((dw = LoadLibraryA("dwmapi.dll"))) { HRESULT (WINAPI *set)(HWND, DWORD, const void *, DWORD) = (void *)GetProcAddress(dw, "DwmSetWindowAttribute"); BOOL dark = 1; if (set) set(win, 20, &dark, sizeof dark); }
    if (online_asked()) page = NPAGE - 1;        /* somebody waits for an answer */
    if (!port_hidden) ShowWindow(win, SW_SHOW);
}

int menu_online(void) { return win && page == NPAGE - 1; }

/* ------------------------------------------------------------ the line on top */
static int find(const char *name, int n, int *p) { int i; for (*p = 0; *p < NPAGE; ++*p) for (i = 0; i < PAGES[*p].n; i++) if ((int)strlen(PAGES[*p].row[i].name) == n && !strncmp(PAGES[*p].row[i].name, name, n)) return i; return -1; }
void menu_next_scale(void) { set_scale(glr_want_scale == 1 ? 2 : glr_want_scale == 2 ? 4 : 1); }
void menu_widescreen(void) { if (gpu_gl) flip(0, 1); }
void menu_init(SDL_Window *w) {
    SDL_SysWMinfo info; int i, p, cw, ch;
    for (p = 0; p < NPAGE; p++) for (i = 0; i < PAGES[p].n; i++) { const row_t *r = &PAGES[p].row[i]; kept[p][i] = r->v && *r->v ? *r->v : r->usual ? r->usual : 1; }
    SDL_VERSION(&info.version);
    if (!SDL_GetWindowWMInfo(w, &info) || info.subsystem != SDL_SYSWM_WINDOWS) return;
    game = info.info.win.window; bar = CreateMenu(); AppendMenuA(bar, MF_STRING, M_SETTINGS, "&Video settings");
    SDL_GetWindowSize(w, &cw, &ch);
    SDL_EventState(SDL_SYSWMEVENT, SDL_ENABLE);                             /* a click arrives among SDL's events */
    if (SDL_GetWindowFlags(w) & SDL_WINDOW_FULLSCREEN_DESKTOP) return;
    SetMenu(game, bar);
    SDL_SetWindowSize(w, cw, ch);                                           /* the picture keeps its size */
}
void menu_show(int on) { if (bar) SetMenu(game, on ? bar : 0); }
void menu_event(const SDL_Event *e) {
    if (e->type == SDL_SYSWMEVENT && e->syswm.msg && e->syswm.msg->subsystem == SDL_SYSWM_WINDOWS && e->syswm.msg->msg.win.msg == WM_COMMAND && e->syswm.msg->msg.win.hwnd == game && !e->syswm.msg->msg.win.lParam && LOWORD(e->syswm.msg->msg.win.wParam) == M_SETTINGS) menu_settings();
}

/* tests: "grass" flips that switch, "rain=50" moves its slider, both with the mouse in the
 * window; "open" clicks the line on top, "pages" writes a picture of each page, "here" of this one as it is, "list" says how all stands */
static void click(float x, float y) { LPARAM at = MAKELPARAM(S(x), S(y)); SendMessageA(win, WM_MOUSEMOVE, 0, at); SendMessageA(win, WM_LBUTTONDOWN, MK_LBUTTON, at); SendMessageA(win, WM_LBUTTONUP, 0, at); }
static void write_page(void) {
    char f[64]; FILE *o; BITMAPFILEHEADER a = { 0x4D42 }; BITMAPINFOHEADER b = { sizeof b }; RECT r; GetClientRect(win, &r); sheet(r.right, r.bottom); draw(); if (getenv("HMBTN_NETLOG")) sprintf(f, "settings_%d_%05u.bmp", page, vblank_count); else sprintf(f, "settings_%d.bmp", page); if (!(o = fopen(f, "wb"))) return;
    a.bfOffBits = sizeof a + sizeof b; a.bfSize = a.bfOffBits + bw * bh * 4; b.biWidth = bw; b.biHeight = -bh; b.biPlanes = 1; b.biBitCount = 32; fwrite(&a, sizeof a, 1, o); fwrite(&b, sizeof b, 1, o); fwrite(dots, 4, (size_t)bw * bh, o); fclose(o);
}
void menu_test(const char *name, int n) {
    int p, i, eq = 0; while (eq < n && name[eq] != '=') eq++;
    if (n == 2 && name[1] == 'x') { set_scale(name[0] - '0'); return; }
    if (n == 4 && !strncmp(name, "open", 4)) { SendMessageA(game, WM_COMMAND, M_SETTINGS, 0); return; }
    if (n == 4 && !strncmp(name, "list", 4)) { for (p = 0; p < NPAGE; p++) for (i = 0; i < PAGES[p].n; i++) { const row_t *r = &PAGES[p].row[i]; int *a = slide_of(p, i); rt_log("settings: %s %s %s %d\n", PAGES[p].name, r->name, is_on(r) ? "on" : "off", a ? *a : -1); } return; }
    if (!win) menu_settings(); if (!win) return;
    { RECT r; GetClientRect(win, &r); sheet(r.right, r.bottom); }
    if (n == 5 && !strncmp(name, "pages", 5)) { for (p = 0; p < NPAGE; p++) { click(40, 16 + p * 41 + 10); write_page(); } return; }
    if (n == 4 && !strncmp(name, "here", 4)) { write_page(); return; }
    if (n == 5 && !strncmp(name, "reset", 5)) { click(WIDE - 60, bh / K - 30); return; }
    if ((i = find(name, eq, &p)) < 0) { rt_log("settings: no \"%.*s\"\n", n, name); return; }
    click(40, 16 + p * 41 + 10); at_row = i; see_row();
    if (PAGES[p].row[i].kind == ACTION) { click(X_ACT(eq < n ? 1 : 0) + 40, row_y(i) + 20); return; }
    if (eq < n && PAGES[p].row[i].kind == CHOICE) { click(X_CHOICE(many(&PAGES[p].row[i])) + W_CHOICE * atoi(name + eq + 1) + 40, row_y(i) + 20); return; }
    if (eq < n) { int v = atoi(name + eq + 1); if (!slide_of(p, i)) return; click(X_SLIDE + SLIDER * v / most_of(&PAGES[p].row[i]), row_y(i) + 20); } else click(X_SWITCH + 20, row_y(i) + 20);
}
