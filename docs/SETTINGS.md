# Settings: what every switch does

Press **F1** in the game, or click **Video settings** on top of the window. Every new thing has its switch there, much of it a slider too, and each change shows at once while you play. **Reset this page** puts a page back as it was delivered.

The game writes your choices into `hmbtn.ini` in its folder. You can also edit that file yourself while the game is closed: one line for each setting, `name = 0` for off, `name = 1` for on. A name that is not in the file has its usual value.

- [Everything off: the original look](#everything-off-the-original-look)
- [Picture](#picture)
- [Plants](#plants)
- [Weather](#weather)
- [Water](#water)
- [Light](#light)
- [Animals](#animals)
- [Details](#details)
- [Sounds](#sounds)
- [Co-op](#co-op)
- [Online](#online)

## Everything off: the original look

Switch off each page in the window, or close the game and put these lines into `hmbtn.ini` (they replace what is in it). Then the game looks and sounds as on the console, and you can switch single things on again with F1.

```
scale = 1
widescreen = 0
storm_shake = 1
grass = 0
flowers = 0
trees = 0
falling_leaves = 0
dandelion_seeds = 0
water_plants = 0
wind = 0
crops = 0
farm_soil = 0
weeds = 0
stones = 0
wood = 0
apples = 0
wild_things = 0
rain = 0
wet_mornings = 0
rain_drops = 0
rainbow = 0
storm = 0
after_storm = 0
weather_indoors = 0
fog = 0
dew = 0
frost = 0
snow = 0
animal_tracks = 0
blizzard = 0
snow_melts = 0
snow_drops = 0
tree_snow = 0
water = 0
night_sky = 0
fish = 0
jumping_fish = 0
caught_fish = 0
angler_light = 0
line_splash = 0
river_ice = 0
water_mill = 0
rocking_ship = 0
hot_spring = 0
sun = 0
real_shadows = 0
cloud_shadows = 0
moonlight = 0
night_lights = 0
room_light = 0
shooting_stars = 0
fireworks = 0
butterflies = 0
birds = 0
seagulls = 0
swallows = 0
small_animals = 0
fireflies = 0
cat = 0
cat_plays = 0
cat_and_dog = 0
cat_house = 0
cat_basket = 0
cat_inner_bowl = 0
muddy_footprints = 0
sand = 0
beach_ropes = 0
sixty_pictures = 0
chimney_smoke = 0
kitchen_steam = 0
food_steam = 0
winter_breath = 0
nature_sounds = 0
footsteps = 0
thunder_sound = 0
blizzard_sound = 0
indoors_sound = 0
mill_sound = 0
tree_snow_sound = 0
fish_splash_sound = 0
cat_sound = 0
```

For the same look with sharper edges, use `scale = 4`.

To get everything back, delete `hmbtn.ini`: the game then starts as it was delivered.

## Picture

| In the window | Key | `hmbtn.ini` | |
|---|---|---|---|
| Resolution | F3 | `scale` | 1, 2 or 4 times the original; up to 8 in the file |
| Widescreen | F2 | `widescreen` | 1 fills the window, up to 21:9; 0 is 4:3 as on the console |
| Full screen | Alt+Enter | `fullscreen` | 1 full screen, 0 in a window |
| 60 pictures a second | | `sixty_pictures` | 1 shows a picture between every two of the game, so everything moves more smoothly; the speed of the game stays the same. 0 is 30 pictures a second as on the console |

Two more are only in the file: `smooth_textures` (1 softens the original textures, 0 as delivered) and `graphics_card` (0 lets the processor draw the plain original picture).

## Plants

| In the window | `hmbtn.ini` | On | Off | Slider |
|---|---|---|---|---|
| Grass | `grass` | Grass on every outdoor map | The painted ground of the original |  |
| Flowers | `flowers` | Wild flowers in the grass, other ones each season; in winter a few snowdrops, Christmas roses and winter aconite in the new snow | None |  |
| Trees | `trees` | New trees on every outdoor map, each of the kind the game has there. The one on the farm is an apple tree: green in spring, in blossom in summer, red apples in autumn, snow in winter | The game's own |  |
| Falling petals and leaves | `falling_leaves` | Cherry petals fall in spring and coloured leaves in autumn; they lie on the ground, float on the water and fly up when somebody walks through them | None | `leaves_amount`, up to 300 % |
| Dandelions and their flying seeds | `dandelion_seeds` | Dandelions grow in spring, summer and autumn, and in dry weather by day their seeds fly on the wind | None | `dandelion_seeds_amount`, up to 300 % |
| Water lilies and reeds | `water_plants` | Water lilies and reeds in the lake, in bloom in summer, yellow in autumn, only dry reeds in winter; not in the farm's pond or the river | None | `water_plants_amount`, up to 100 % |
| Wind | `wind` | How strongly grass, trees and rain move: percent, 100 as delivered; it blows harder in rain, storm and snow | 0: nothing moves | `wind`, up to 200 % |
| Crops | `crops` | The crops on the field and in the greenhouse are real plants in the shape of the game's own at every stage, they move in the wind and give way to the player, and so are the vegetables and fruits he carries, which break into pieces when thrown down | The game's own pictures |  |
| Hoed soil with real furrows | `farm_soil` | The hoed squares on the field and in the greenhouse are real soil with furrows, dark when watered | The game's own pictures |  |
| Weeds on the field | `weeds` | The weeds on the field are real plants, in the shape of the game's own, dry ones in autumn | The game's own pictures |  |
| Stones on the field | `stones` | The stones and rocks on the field are real ones, in the shape of the game's own, with snow on them in winter | The game's own pictures |  |
| Branches, logs and stumps | `wood` | Branches, logs, broken posts and stumps on the field are real ones too, with snow on them in winter | The game's own pictures |  |
| Apples under the tree | `apples` | The apples under the farm's tree in autumn, and the one that he carries, are real ones that break into pieces when he throws them down | The game's own pictures |  |
| Wild plants and mushrooms to pick | `wild_things` | The wild flowers, mushrooms, truffles, bamboo shoots, grapes and coloured grasses to pick up, the ores, coins and other finds of the mines and the power berry are real ones, in the shape of the game's own, on the ground, in the hands and thrown down, and so are the flowers and orange fruit cut on the field once he holds them | The game's own pictures |  |

## Weather

| In the window | `hmbtn.ini` | On | Off | Slider |
|---|---|---|---|---|
| Rain | `rain` | The new rain, with puddles on the ground but not on hoed squares | The original drops | `rain_amount`, up to 200 % |
| Wet ground on the morning after rain | `wet_mornings` | On the morning after rain or a storm the ground, stones and roofs are still wet and shine, puddles stay and drops fall from the roofs, until it has all dried in the course of the morning; not in winter | Dry at once |  |
| Water drops after rain | `rain_drops` | Then single drops fall from roofs and trees, fewer as the morning goes on | None | `rain_drops_amount`, up to 400 % |
| Speed of the drops after rain | | | | `rain_drops_speed`, up to 300 % |
| Rainbow | `rainbow` | On some clear mornings after a day of rain or storm a rainbow stands over the farm, the lake, the spring, the summit, the meadow or the beach, and fades before noon; not in winter | None | `rainbow_brightness`, up to 200 % |
| Storm with lightning | `storm` | Dark clouds, lightning and thunder in a storm | Only stronger rain | `lightning_brightness`, up to 150 % |
| What a storm leaves behind | `after_storm` | On the day after a summer storm torn twigs and green leaves lie about, and seaweed, shells and driftwood on the beach; from 18:00 half of it goes, once he has been in a house or is on his farm, the rest while he sleeps | Nothing | `after_storm_amount`, up to 300 % |
| Screen shaking in storms | `storm_shake` | The game shakes the picture in storms and blizzards, as it always did | The picture stays still (as delivered) |  |
| Weather seen from indoors | `weather_indoors` | Rain and snow are seen on the windows indoors and lightning on the floor | None |  |
| Morning fog | `fog` | Fog on some mornings, when it would come in real life: after clear, still nights, most in autumn and after a rainy day, seldom in summer; it gathers at night and the sun burns it off by about 7:30 to 11:00; thin mist on the water at dawn and in the rain; whoever walks through it pushes it aside and it swirls behind him | None | `fog_thickness`, up to 150 % |
| Morning dew | `dew` | Drops glitter in the grass on about one morning in four in spring and summer, until about 8:00 | None | `dew_amount`, up to 200 % |
| Morning frost | `frost` | On cold clear mornings in late autumn and winter white frost lies on the land until the sun melts it | None | `frost_amount`, up to 150 % |
| Snow | `snow` | Deep snow in winter: tracks, snow and icicles on the buildings, real snowfall and the sound of steps in it | The game's own white ground | `snowfall_amount`, up to 200 % |
| Animal tracks in the snow | `animal_tracks` | Animals leave tracks in the snow, each its own: birds and hens three toes, dog and cat paws, rabbits their hops, cows and sheep split hooves, horses round ones; in the morning some trails of the night are already there, other ones every day, and new snow fills them | Only people leave tracks | `animal_tracks_amount`, up to 300 % |
| Blizzard | `blizzard` | A real blizzard in winter: driving snow, gusts that turn everything white, snow blown off roofs and trees, white walls and a howling wind; about two of ten are that strong, the others are milder | Thick snowfall | `blizzard_strength`, up to 150 % |
| Snow that melts on clear days | `snow_melts` | On clear winter days the snow melts bit by bit and last autumn's ground shows through; new snow covers it again | It stays equally deep all winter | `snow_melts_speed`, up to 300 % |
| Water drops from the melting snow | `snow_drops` | Now and then a water drop falls from roofs and trees while the snow melts | None | `snow_drops_amount`, up to 400 % |
| Speed of the drops from the snow | | | | `snow_drops_speed`, up to 300 % |
| Snow that slides from the trees | `tree_snow` | The snow on the trees really falls: now and then a piece slides off, breaks up and stays as a heap on the ground, and the branch it lay on is bare; hitting a tree with the axe shakes snow down too. After about three days without snowfall the trees are mostly green, and the next snowfall covers them again. Kept with each save in `memcards/tree_snow.dat` | None | `tree_snow_amount`, up to 400 % |

## Water

| In the window | `hmbtn.ini` | On | Off | Slider |
|---|---|---|---|---|
| Water | `water` | Clear blue water in the rivers, ponds, the lake, the cave and the sea: a bed of stones, waves, mirror and rings of the rain | The game's own |  |
| Stars and moon in the water | `night_sky` | On clear nights the stars and, when it shines, the moon are mirrored in the water | None |  |
| Fish | `fish` | Every fish let go in the pond swims there, and a few live in the river | None |  |
| Fish that jump | `jumping_fish` | Now and then a fish leaps out of the water with a splash: any fish in the rivers and the pond, only carp in the lake, only char in the goddess' spring, none in the sea; more often in the early morning and towards evening, seldom in winter, never in a storm or where the water is frozen | They stay under water | `fish_jump_amount`, up to 400 % |
| The fish that he catches | `caught_fish` | The ten fish he catches and carries in a new look that keeps the old size, pose and colours | The original pictures |  |
| The angler's lamp glows | `angler_light` | The angler's lamp glows softly at night and in dark places | Dark |  |
| Splash and rings at the fishing line | `line_splash` | A splash and rings where the fishing line lands and where a fish bites | None |  |
| Ice along the banks in winter | `river_ice` | In winter ice grows out from the banks of the river and the waterfall pool, wider over the first week and less when the snow melts | None | `river_ice_width`, up to 200 % |
| Water mill | `water_mill` | The wheel of the water mill turns in real water | The game's own |  |
| The ship at the beach rocks | `rocking_ship` | The ship at the beach rocks gently on the water, more when it blows | It stands still | `rocking_ship_amount`, up to 300 % |
| Steam over the hot spring | `hot_spring` | Real steam rises from the hot spring, more in the cold and at night | The flat haze | `hot_spring_steam`, up to 200 % |

## Light

| In the window | `hmbtn.ini` | On | Off | Slider |
|---|---|---|---|---|
| Sun and shadows | `sun` | A sun that follows the clock, with shadows | None | `shadow_darkness`, up to 150 % |
| Real shadows for people and animals | `real_shadows` | People, animals, stones and weeds have real shadows while the sun is on | The round dots |  |
| Cloud shadows | `cloud_shadows` | On clear days the soft shadows of a few clouds drift over the land with the wind | None | `cloud_darkness`, up to 200 % |
| Moonlight | `moonlight` | On some clear nights, by chance, the moon shines and throws shadows | Every night is the same | `moon_brightness`, up to 150 % |
| Lamps, lit windows and the bonfire | `night_lights` | The street lamps burn from dusk to dawn and the windows are lit until people go to bed; they light the ground, throw shadows and shine in puddles; the bonfire of the festival burns with new flames and lights the square and everybody around it | The dark ones and the flat fire of the original | `lamp_brightness`, up to 200 % |
| Light and shadows indoors | `room_light` | In every house, shop and stable the sun comes in through the windows, lamps and fires light the rooms in the evening, logs burn in the open fireplaces, and furniture and people have real shadows; the sun shines through the glass of the greenhouse, and a lantern goes with him in the mines | The same light all day as in the original | `room_brightness`, up to 200 % |
| Shooting stars | `shooting_stars` | On clear nights a shooting star falls now and then, mirrored in the water and, on the summit, in the sky itself; many on Spring 22, Summer 12, Autumn 21 and Winter 14 | None |  |
| Fireworks | `fireworks` | Real fireworks on the night of the fireworks | The game's own |  |

## Animals

| In the window | `hmbtn.ini` | On | Off | Slider |
|---|---|---|---|---|
| Butterflies | `butterflies` | Butterflies that visit the flowers from spring to autumn | None | `butterflies_amount`, up to 200 % |
| Birds | `birds` | Small flocks that peck, fly up and sit in the trees | None | `birds_amount`, up to 200 % |
| Seagulls | `seagulls` | A few seagulls at the beach, all year, in other places each time, away at night | None |  |
| Swallows | `swallows` | Swallows from early spring to early autumn: they build mud nests under the roofs of the farm, the poultry farm, the ranch and the village, feed their young, hunt low over the lake, gather on the ledges in autumn and leave; the nests stay empty in winter | None | `swallows_amount`, up to 300 % |
| Small animals | `small_animals` | Rabbits, squirrels, frogs, dragonflies, a hedgehog, crabs and ducks, each in its own places, seasons and hours | None | `small_animals_amount`, up to 200 % |
| Fireflies | `fireflies` | On clear summer nights fireflies glow by the river, the ponds and the lake, and scatter when somebody walks into them | None | `fireflies_amount`, up to 300 % |
| The cat | `cat` | A cat lives on the farm. At first she runs away; put fish, milk, cheese, egg, meat or a riceball into the bowl beside the house door with Cross and go away, and she comes to eat. After three days with food she can be stroked, after three days with stroking she can be lifted, carried and put down, all with Cross; one feeding and one stroking a day count. Kept with each save in `memcards/cat.dat` | No cat |  |
| The cat plays | `cat_plays` | Now and then, by day in dry weather, she hunts butterflies and pounces in the grass | None |  |
| The cat and the dog | `cat_and_dog` | On dry days the cat now and then goes to the dog: they greet, chase each other, the dog rolls on its back, and often they nap side by side; call or lift the dog and it comes away at once | Each keeps to itself | `cat_and_dog_amount`, up to 300 % |
| The cat comes into the house | `cat_house` | Once she trusts him altogether she comes into his house from 6 in the evening until 6 in the morning and when it rains or snows, and sleeps there | She stays outside |  |
| Cat basket | `cat_basket` | Gotz sells a cat basket in his workshop for 1500G; from then on it stands in the house and she sleeps in it | Not for sale and not shown |  |
| Food bowl in the house | `cat_inner_bowl` | A second food bowl in the house, which comes with the basket | None |  |
| Colour of the cat | `cat_colour` | 0 orange, 1 black and white, 2 grey, 3 three colours | | |
| Shape of the cat | `cat_shape` | 0 a small picture like the game's dog, 1 smooth 3D | | |

## Details

| In the window | `hmbtn.ini` | On | Off | Slider |
|---|---|---|---|---|
| Muddy footprints | `muddy_footprints` | Wet earth takes footprints in the rain, on the morning after and where the field was watered, and muddy shoes leave marks on stone, boards and floors | None |  |
| Beach sand with footprints | `sand` | Sea sand on the beach with footprints and the sound of steps in it | The game's own |  |
| Ropes on the beach | `beach_ropes` | The ropes lying on the beach in spring and autumn are real ones; needs the beach sand | The game's own pictures |  |
| Smoke from the chimneys | `chimney_smoke` | The chimneys smoke in the morning and in the evening, the hut in the forest all day; the smoke goes with the wind and hangs low in the rain | Only the game's own over the hut | `smoke_thickness`, up to 200 % |
| Steam from the stove | `kitchen_steam` | When he has cooked, steam rises from his stove for a while | None |  |
| Steam from hot food | `food_steam` | Hot food steams a little in his hands until it has cooled down | None | `food_steam_amount`, up to 300 % |
| Breath in the cold | `winter_breath` | Outdoors in winter one sees the breath of people and animals | None |  |

## Sounds

| In the window | `hmbtn.ini` | On | Off | Slider |
|---|---|---|---|---|
| Nature | `nature_sounds` | Birds sing in the morning, crickets on summer and autumn nights, and the river, the lake and the waterfall are heard nearby | Only the game's own sounds | `nature_volume`, up to 200 % |
| Footsteps | `footsteps` | His steps sound like the ground he walks on: paving, grass, earth, hoed soil, boards, carpet, tiles, straw, the mines and puddles, each in time with his feet | One sound for every ground as in the original | `footsteps_volume`, up to 200 % |
| Thunder | `thunder_sound` | Thunder in a storm | Silent | `thunder_volume`, up to 150 % |
| Blizzard wind | `blizzard_sound` | The howling wind of a blizzard | Silent | `blizzard_volume`, up to 200 % |
| Rain, thunder and wind heard indoors | `indoors_sound` | Rain, thunder and wind heard through the walls | Silent (as delivered) | `indoors_volume`, up to 100 %, usually 40 |
| Water mill | `mill_sound` | The water mill is heard | Silent (as delivered) | `mill_volume`, up to 100 %, usually 40 |
| Snow falling from the trees | `tree_snow_sound` | Snow that lands is heard | Silent (as delivered) | `tree_snow_volume`, up to 100 %, usually 40 |
| Splash of the fish that jump | `fish_splash_sound` | The splash is heard | Silent | `fish_splash_volume`, up to 100 %, usually 40 |
| The cat | `cat_sound` | Meows and purrs | Silent | `cat_volume`, up to 100 %, usually 40 |

## Co-op

| In the window | `hmbtn.ini` | On | Off |
|---|---|---|---|
| Play with a second player | `coop` | A second game opens for player 2, on the same farm | One player (as delivered) |
| The screen | `coop_screen` | 0 left and right, 1 top and bottom, 2 two windows | |
| Controllers | `coop_controllers` | 0 as they are, 1 swapped | |
| Sounds of player two's game | `coop_sound` | Player 2's game is heard too, without its music | Silent |
| What the other one picks up | `coop_news` | A small window says what the other one has found, wherever you are | None |
| Show both of you on the map | `coop_find` | The game's map (Select) shows where each of you is | The map as in the original |
| Bump into each other | `coop_bump` | You cannot walk through each other; pushing for a second gets you past | You walk through each other |
| Give each other things | `coop_give` | Hold a thing, face the other one and press Cross | No giving |

## Online

| In the window | `hmbtn.ini` | On | Off |
|---|---|---|---|
| Find each other nearby | `online_nearby` | Farms in your home network, Radmin VPN and the like are found without a code | Only with a code |
| Ask my router to let the friend in | `online_router` | When you invite, the game asks your router to open a way in, and closes it again afterwards | The router is left alone |
| Smooth movement of the other player | `online_smooth` | Evens out the other one's steps on an uneven connection | Shown as they arrive |
| Show the ping | `online_ping` | The ping stands small at the bottom of the picture | None (as delivered) |
| Connection report | `online_report` | Writes `online_report.txt` beside the game: ping and losses, no addresses and no codes | None |

On a friend's farm the pages Weather and Animals, the wind, the falling leaves, the dandelion seeds and the fish follow the friend's settings; your own come back when you leave.

When you invite or join with a code, the game asks a public server (Cloudflare or Google) for your internet address, so that it can go into the code. The game itself runs directly between the two PCs.

Some things rest on others: without the new snow there are no tracks in it, without the new water no fish. The window says what a switch needs.
