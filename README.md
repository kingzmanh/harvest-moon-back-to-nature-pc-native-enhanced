# Harvest Moon: Back to Nature — PC native

Harvest Moon: Back to Nature (PlayStation, USA, 2000, SLUS-01115) running as a native 64-bit Windows program, with a new look: grass, trees, water, weather, light, wildlife and a cat, and with co-op for two players, on one PC or online.
The game's own code is translated to C ahead of time and compiled into `hmbtn.exe`; the console's libraries, graphics, sound and controller are replaced by PC code. It doesn't use an emulator.
**Every new thing can be [switched off](#switching-things-off)**, one by one or all together, down to the picture of the console.
No game data is included: you supply your own copy of the disc.

https://github.com/user-attachments/assets/dce13ec0-3cff-4267-8804-efac8457a4ec

[The trailer in full quality](https://github.com/kingzmanh/harvest-moon-back-to-nature-pc-native-enhanced-online/releases/download/v1.0/Harvest-Moon-Back-to-Nature-PC-Native-Trailer.mp4) (100 MB)

**Co-op for two (work in progress):**

https://github.com/user-attachments/assets/f2d28139-1ba1-4a13-86e1-4b06ce080a72

[The co-op trailer in full quality](https://github.com/kingzmanh/harvest-moon-back-to-nature-pc-native-enhanced-online/releases/download/v1.0/Harvest-Moon-Back-to-Nature-PC-Native-Co-op-Trailer.mp4) (105 MB)

| | |
|---|---|
| ![The farm in spring](docs/spring.jpg) | ![Summer at the lake](docs/summer.jpg) |
| ![Autumn in the village](docs/autumn.jpg) | ![A winter evening](docs/winter.jpg) |

Features: grass, flowers, trees and crops that move in the wind; clear water with fish, water lilies and a real waterfall; rain with puddles, storms with lightning, fog, dew, frost, deep snow, blizzards and rainbows; a sun that follows the clock with real shadows, moonlight, street lamps and lit rooms; birds, swallows, seagulls, butterflies, fireflies, rabbits, squirrels and ducks; a cat to feed, stroke and carry; sounds of nature and footsteps; widescreen up to 21:9; 1x, 2x or 4x resolution; any controller or the keyboard; [co-op for two (work in progress)](#co-op-for-two-work-in-progress). The people, the animals of the farm, the houses, the text and the menus are the game's own.

## Install

Run `Harvest-Moon-Back-to-Nature-PC-Native-Setup.exe` and pick your own copy of the game: the **Harvest Moon: Back to Nature (USA)** PlayStation disc image, the `.bin`, or the `.cue` with its `.bin` next to it.

Setup copies the disc into the game folder (about 200 MB), so the image is never needed again. The saves are in the `memcards` folder there; uninstalling leaves them.

Without the installer: start `hmbtn.exe`; if it finds no disc it asks for the image. `hmbtn.exe --import FILE` does the same without asking.

Silent install: `Harvest-Moon-Back-to-Nature-PC-Native-Setup.exe /VERYSILENT /GAMECOPY="C:\path\Harvest Moon - Back to Nature (USA).bin"`. The installer is built with Inno Setup: `sh build.sh release`, then `ISCC installer\harvest-moon.iss`.

The new look needs a graphics card with OpenGL 4.5. Without one the game runs with the original picture.

## Co-op for two (work in progress)

Two players share one farm: the fields, the animals, the money and the calendar. Each has a bag, tools, friendships and a house of his own, and each can marry and have a child. You can work side by side or go separate ways, one in the mine and the other in town.

- **Together:** fish, hand each other things, use the hot spring, watch story scenes when you are in the same place, and go to the festivals. In the swimming race, the cooking contest and the dog and horse races you play against each other, in the tomato festival on the same team.
- **The night** comes when both are in bed.
- **Where is the other one?** Press Select: the map shows both of you.
- Player 2 wears a red cap.

**On one PC:** load your farm, press **F1**, open the page **Co-op** and switch on **Play with a second player**. A second game opens beside yours. With two controllers each player has one; with one, player 2 has it and player 1 uses the keyboard.

**Online:** both need the same version of this port, and each needs their own copy of the game. Press **F1** and open the page **Online**.

| | |
|---|---|
| Same home network, or a network such as Radmin VPN | The host presses **Invite**. The friend sees the farm in the list and presses **Join**, and the host presses **Let in** |
| Over the internet | The host presses **Invite**, then **Copy**, and sends the code to the friend. The friend copies it and presses **Join** |
| The friend cannot get in | The friend sends back the reply code from the same page, and the host copies it and presses **Paste**. If that does not help either, use Radmin VPN |

The invite code contains your internet address, so give it only to your friend. The farm is saved on the host's PC, with everything player 2 owns there; when the same farm is opened again, player 2 goes on from there. Save your own farm before you join a friend.

## Switching things off

Press **F1** while you play, or click **Video settings** on top of the window. The window has a page each for the picture, plants, weather, water, light, animals, details and sounds, and two for playing together: co-op and online.

| | |
|---|---|
| ![The page Plants](docs/settings_plants.png) | ![The page Weather](docs/settings_weather.png) |

- **One thing off:** click its switch. It is gone at once, in the running game, and stays off the next time.
- **More or less of it:** many things have a slider: how much rain, how many birds, how bright the lamps are, how loud the footsteps sound.
- **As it was delivered:** **Reset this page** at the bottom.
- **The original game:** set 1x and switch off widescreen on the page Picture, then every switch on the other pages. Or do it all in one go: close the game and put the lines from [Everything off](docs/SETTINGS.md#everything-off-the-original-look) into `hmbtn.ini` in the game folder.

| Key | Does |
|---|---|
| F1 | Video settings |
| F2 | Widescreen on or off (off is the original 4:3) |
| F3 | Resolution: 1x (the original), 2x or 4x |

| Page | What can be switched off there |
|---|---|
| Picture | Higher resolution, widescreen, full screen |
| Plants | Grass, flowers, trees, falling petals and leaves, dandelions, water lilies, wind, the new crops, soil, weeds, stones, wood, apples and wild plants |
| Weather | Rain, wet mornings, drops, rainbow, storm, what a storm leaves behind, fog, dew, frost, snow, animal tracks, blizzard, melting snow, snow that slides from the trees |
| Water | Water, stars in the water, fish, jumping fish, ice, the water mill, the rocking ship, steam over the hot spring |
| Light | Sun and shadows, cloud shadows, moonlight, lamps and lit windows, light indoors, shooting stars, fireworks |
| Animals | Butterflies, birds, seagulls, swallows, small animals, fireflies, and the cat with all she does |
| Details | Muddy footprints, beach sand, smoke, steam, breath in the cold |
| Sounds | Nature, footsteps, thunder, blizzard wind, the cat and more, each with its own volume |
| Co-op | The second player, bumping into each other, giving each other things, both faces on the map, the note about what the other one picks up |
| Online | Finding farms nearby, opening the router, smooth movement, the ping, the connection report |

What each switch does, and its name in `hmbtn.ini`: **[docs/SETTINGS.md](docs/SETTINGS.md)**.

## Play

| PlayStation | Keyboard | Controller (by position) |
|---|---|---|
| D-pad | Arrow keys | D-pad or left stick |
| Cross | C | bottom (Cross / A) |
| Circle | V or S | right (Circle / B) |
| Square | X | left (Square / X) |
| Triangle | Z or W | top (Triangle / Y) |
| L1 / R1 | A / D | shoulders |
| L2 / R2 | Q / E | triggers |
| Start | Enter or Esc | Start / Options |
| Select | Backspace or Space | Back / Share |

| Key | Does |
|---|---|
| F1 | Video settings |
| F2 | Widescreen on or off |
| F3 | Resolution 1x, 2x, 4x |
| Alt+Enter | Full screen |
| F12 | Screenshot |

## The cat

A cat lives on the farm. At first she runs away. Put fish, milk, cheese, an egg, meat or a riceball into the bowl beside the house door with Cross, then go away, and she comes to eat. After three days with food she can be stroked; after three days with stroking she can be lifted and carried. Once she trusts you she comes into the house in the evening and in bad weather, and Gotz sells a basket for her. Colour, shape and everything she does are on the page Animals.

## Build

Needs gcc (MinGW-w64) with bash, make and SDL2 from MSYS2 (`pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-SDL2 make`), Python 3 with numpy, scipy and Pillow, and your copy of the game.

```
python tools/iso_ls.py "Harvest Moon - Back to Nature (USA).bin" game     # the disc's files
python tools/afile_unpack.py game game/afile                              # the 13 parts of the program
sh build.sh gen                                                           # MIPS -> C (src/gen)
sh build.sh art                                                           # grows the trees, crops, finds and fish (assets/)
sh build.sh                                                               # -> hmbtn.exe
sh build.sh release                                                       # what the installer packs (put SDL2.dll beside hmbtn.exe first)
ISCC installer\harvest-moon.iss                                           # -> installer/Output/Harvest-Moon-Back-to-Nature-PC-Native-Setup.exe
```

The generated C in `src/gen/` is made from the game's program, so it is not in this repository.

## How it is put together

| Part | What it is |
|---|---|
| `tools/recomp.py`, `images.py`, `mips.py` | The game's MIPS code to C: one C function per game function, for the program and its 13 overlays |
| `re/symbols.tsv` | Names for the game's functions and data |
| `src/port/main.c`, `import.c`, `cdrom.c` | Start-up, taking over the player's disc, reading it |
| `src/port/rt_core.c`, `gte.c`, `timers.c`, `hle_*.c` | What the generated code calls: memory, 3D math, clock, and PC code in place of the console's libraries |
| `src/port/gpu.c`, `glr.c`, `wide.c` | The picture: the console's own way of drawing, and the sharp OpenGL one with depth, shadows and widescreen |
| `src/port/spu.c`, `platform.c`, `card.c` | Sound, window, controllers, memory card |
| `src/port/menu.c`, `amount.c` | The Video settings window, switches and sliders |
| `src/port/grass.c`, `tree.c`, `water.c`, `rain.c`, `snow.c`, `sun.c`, `rooms.c`, `cat.c` … | One file for each new thing |
| `tools/apple_tree.py`, `world_trees.py`, `crops.py`, `wild.py`, `catch.py`, `leap.py` | The programs that grow the trees, crops, finds and fish |
| `src/port/second.c`, `link.c`, `share.c`, `coop.c`, `scene.c` … | Co-op: the second game, the wire between the two, what they share, the other player in the picture, story scenes together |
| `src/port/net.c`, `netdoor.c`, `online.c` | Online play |
| `installer/harvest-moon.iss` | The Windows installer |

- The new plants, stones and fish keep the shape, size and colours of the game's own, so everything is still where and what it was.
- The new look only reads the game (where he stands, the hour, the season, the weather); the rules, people and events are untouched. The cat with her basket and co-op are the only additions to play; without a second player the game is the same as before.
- `hmbtn.log` next to the exe records what the program did.

## Testing

Everything here runs with no window on screen and no sound.

```
HMBTN_HIDDEN=1 HMBTN_TURBO=1 HMBTN_SHOTTO=2000 hmbtn.exe       # hidden run of 2000 pictures, as fast as it goes
HMBTN_INPUT="1000:start,1100:start,1300:cross"                 # scripted buttons (picture:button), see tools/input.py
HMBTN_SHOTS=100                                                # every 100th picture as shot_*.bmp
HMBTN_WAV=sound.wav                                            # the sound into a file
hmbtn.exe --import FILE [FOLDER]                               # the installer's step
```

## Credits

Harvest Moon: Back to Nature © 1999, 2000 Victor Interactive Software, published by Natsume. This repository contains none of the game's code or data.
Many of the function names come from two public-domain decompilations of the game: [backtonature-decompiled](https://github.com/beruanglaut-com/backtonature-decompiled) and [hmbtn-decomp](https://github.com/coalslav/hmbtn-decomp).
Window, sound output and controllers: [SDL2](https://www.libsdl.org).
