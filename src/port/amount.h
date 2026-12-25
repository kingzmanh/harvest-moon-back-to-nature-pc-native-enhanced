/* amount.c: how much of each thing, in percent; 100 is what it was made with. The
 * Video settings window has a slider for each. */
#pragma once
enum { AM_RAIN, AM_SNOWFALL, AM_FOG, AM_LIGHTNING, AM_BLIZZARD, AM_CLOUDS, AM_RAINBOW, AM_FROST, AM_DEW, AM_SHED, AM_HOTSPRING, AM_SMOKE,
       AM_SHADOWS, AM_MOON, AM_LAMPS, AM_ROOMS, AM_FIREFLIES, AM_BUTTERFLIES, AM_BIRDS, AM_CRITTERS, AM_LEAVES, AM_JUMP, AM_THAW, AM_DROPS, AM_DROPSPEED, AM_ICE, AM_RAINDROPS, AM_RAINDROPSPEED, AM_FOOD, AM_SEEDS, AM_SHIP, AM_LILIES, AM_AFTER, AM_TRACKS, AM_PALS, AM_SWALLOWS,
       VOL_NATURE, VOL_STEPS, VOL_THUNDER, VOL_BLIZZARD, VOL_INDOORS, VOL_MILL, VOL_SHED, VOL_JUMP, VOL_CAT, AMOUNTS };
extern int port_amount[AMOUNTS];
extern int sound_thunder, sound_blizzard, sound_indoors, sound_mill, sound_shed, sound_jump, sound_cat;       /* hmbtn.ini: 1 heard, 0 not; the others belong to their own switch */
#define AMT(k) (port_amount[AM_##k] / 100.0f)
const char *amount_name(int k);         /* as in hmbtn.ini */
int amount_usual(int k);
int amount_most(int k);
void amounts_load(void);
void own_sound(void (*make)(short *pcm, int frames), short *pcm, int frames, int which, int on);       /* one of our sounds at its volume */
