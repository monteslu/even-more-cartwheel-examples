# Changelog

## 0.87.3

- **Beatsync** adds moving folds to the northern lights and cloud bands to the ringed planet. The note lanes stay bright against the nebula.
- **Pinball** lights the ramp rails and cabinet trim on Coral Deep. The cabinet lights spill across the navy carpet.
- **Jewels** catches warm and cool studio lights on the facets of the stones. Blue and violet velvet helps the outlines stand out.

All three games have new launcher screenshots and README galleries.

## 0.87.2

- **Destructo** shows water spreading through the Hoover Dam breach in a continuous sheet with moving crests. Softer stone edges, mineral streaks, windblown clouds and haze make the landmarks easier to pick out. Trees now stand on the hills as drawn. Refreshed the launcher art and gallery.

- **Jewels** now checks the two ordinary clears after a cascade with Cartwheel Engine v0.227.0 in a separate [CPU replay](games/jewels/README.md#check-the-last-two-payouts). The control credits one point too little per clear.

## 0.87.1

- **Beatsync**: the desktop build no longer reads freed memory when it closes. The metal hall's beams and the flutes of its far wall share one material, and the flutes held no reference of their own, so closing the game released the material once too often. Carts never close their worlds and were not affected.
- **Every game**: built against Cartwheel Engine v0.129.3, which lets a debug build of a game close without stopping over the models and materials the game still holds, and compiles text drawn with a style written in the call in a debug build. Release builds and carts draw and play as before.

## 0.87.0

- **Every game**: a Display resolution setting in the Graphics page: Auto (the size the player's host asks for, as before), 720p, 1080p, 1440p or 2160p. On play.wasmcart.org, which asks every game for 720p, a player can pick 1080p or 1440p in the game itself. The page asks before it keeps a larger size and goes back after ten seconds without an answer; menus, HUD and text keep their layout and get sharper, and the choice is saved with the other graphics settings.
- **Every game**: built against Cartwheel Engine v0.129.2, which also fixes a stop some frames after the picture was made larger on Low or Very Low in a scene with many lights.

## 0.86.0

- **Every game for more than one player** says in its cart how many can play at once (the manifest's `players`), so a launcher or play.wasmcart.org can offer it to several people: four for Destructo, Detexto, Pinball, Skate and Towers, two for Beatsync, Ember Throne and Lanternfall. Erosion and Jewels are for one player and say nothing.
- **Every game**: built against Cartwheel Engine v0.128.0, which writes that count into the cart from the game's project.

## 0.85.0

- **Destructo**: windblown grass, foothills and clouds frame every city. The city and the harbour have their own rooflines, with clusters of towers inland and warehouses along the waterfront.
- **Every game**: built against Cartwheel Engine v0.127.5. On WebGPU, characters whose skeletons differ by a few bones, and morphed meshes of any size, now share shader programs, so new characters cause fewer first-draw stalls.

## 0.84.0

- **Skate**: grind lines branch across all five parks. Shift trucks mid-grind, transfer sideways between rails, flip out of a rail and pump the landing. Link different flips on the catch, time a Snap Catch from a flip into a grab, rescue a partial spin with a Scrub Slide and roll out through a manual; a steady manual earns a full-height Spring Pop. Each park start teaches its trick and replays a transfer line from rest, Free Skate keeps a spot best, and instant retries catch a fresh ollie. Riders start in their own stance, plant each stride, animate toe and heel flicks and carry their weight between rails. Rooftops gets a lit skyline with fire escapes and two elevated metro lines, Big Sky fills its grandstands and layers its canyon, Sunnyside adds beach courts and picnic groves, Timber Yard opens a loading bay under a forest skyline, and Civic Plaza gets a fountain with a station clock. Every rider has a printed deck.
- CI installs its build packages from the Ubuntu archives only, so an unavailable third-party package feed no longer stops a build.

## 0.83.0

- **Skate**: Sunnyside riders stay readable against the pier, and the seawall is painted. Scores, balance and goal progress stay legible in all four split-screen views. The trucks articulate under the rider and all four wheels stay grounded through carves. Parked cars sit on the road with modelled wheels, glass and bodywork, and Civic Plaza has branching maples with layered autumn crowns. The HUD uses the Bungee typeface (SIL Open Font License).

## 0.82.1

- The examples build against Cartwheel Engine v0.127.4. On WebGPU, a scene with a lot of geometry no longer risks stopping the game while it loads: the engine now sends large buffers to the GPU in parts of 4 MiB. A light turned down to zero no longer takes one of the places among the lights that shine through volumetric fog, so the lit ones after it show in the fog.

## 0.82.0

- **Lanternfall** gives both lamplighters new hood, boot and cape details. Their feet plant as they turn, the scarf follows each stride, and the lantern swings with the staff. Behind them the old city rises through layered forests, vaulted aqueducts and broken shafts of light. Ledges now show their material in the grain, metalwork and chipped edges.
- **Skate** gives all four riders new silhouettes and carries each push through the toe, shoulders and chest. Rider shadows now cover both halves of the parks. Civic Plaza has autumn trees, Big Sky hosts a sunset festival and trains pass through the rain over Rooftops.

## 0.81.2

- **Ember Throne**: darker silt breaks up the gravel on the willow crossing. Softer sunlight preserves the marble detail above the temple steps, and reflected light lifts the shadows below. The temple paving stays clear of grass. Smaller groups of willows let the far bank render at lower detail.

## 0.81.1

- **Ember Throne**: softer bright foliage and cooler shade in the woodland, with the ferns under tall glowcaps lit. The Tidecaller is framed against stone with her violet robe restored in the court light, and her robe follows her legs on stairs and turns. The Lancer's coat settles faster after a stop. Both shortcut doors are framed in oak and gold trim. Jade petals and bronze seams stand out against dark stone in the temple court.

## 0.81.0

- **Ember Throne**: The Wanderer relaxes her guard and follows the Guide with her eyes during the opening conversation. A new close-up shows her reaction before the player chooses a reply. The woodland keeps its rocky skyline with lighter distant meshes.
- **Skate**: All four riders have new faces, proportions, clothing and stances. Their shoulders roll through turns and landings, and fingers curl on grabs.

## 0.80.0

- **Ember Throne** has a new cast, regional lighting, denser planting and rebuilt landmarks from the village gate to the royal court. Characters turn their heads, plant their feet and follow slopes more naturally. Distant characters skip unnecessary animation work.
- **Skate** adds a pier and palms to Sunnyside, morning light to Timber Yard, a sandstone canyon to Big Sky and a dusk skyline to Rooftops. The opening lesson now keeps controls clear of the board.
- The examples build against Cartwheel Engine v0.127.3.

## 0.79.0

- **Show controls: On / Off** in every game's Settings: Off hides the reminder of the buttons drawn during play
  (beatsync's count-in, destructo's and detexto's hints, Ember Throne's first minute, erosion's and skate's first
  seconds, jewels' how to play, lanternfall's opening line, pinball's column, towers' building hints). On by default,
  kept in the save. Prompts that ask for something now (pinball's launch, jewels' Hint, towers' build choices) and the
  touch buttons always show. beatsync's box behind Settings is taller for the new row.
- **Every game on cartwheel-engine 0.127.0** (from 0.126.5), whose one fix for a player is a Water3D that keeps its
  surface object when a graphics preset change rebuilds it. No shader changed, so no program table did.

## 0.78.27

- **Ember Throne loads in about a third of the time**: 25 s to 7 on GL and 27 s to 10 on WebGPU at 60 frames a second on
  a fast machine. Most of the wait was one search on one thread: which of the world's faces share a plane, to lay them
  a centimetre apart. Its answer is the same every load (2,532 corners), so it is kept in the cart now with a hash of the
  world it was made from (120 KB; a world that is not that one is searched as before). The figures' models also decode
  side by side, and no step of the build holds a frame long: the files a step loaded all in one come one a frame, the
  cliffs' rocks stop at 20 ms a frame, and the land is shaped on every thread. Frames 2 to 1200 of the self-playing
  cart are the same to the bit on GL and WebGPU.
- **Tests**: `tests/emberthrone-load.mjs` holds a player's load (the real clock, 60 frames a second) to 16 s, every
  region to the kept answer, the longest build step to 250 ms, and the world that answer gives to the searched one, to
  the bit. Its controls (the search at load, nothing laid apart, the world built in one frame) fail as they must.

## 0.78.26

- **Every game on cartwheel-engine 0.126.5** (from 0.126.3). Its fixes: a game that names more than 512 debug values
  no longer writes past the engine's table into its own state in a release cart (the table holds 1,024 now), and a
  native WebGPU build with triangle culling no longer crashes now and then.
- **Tests**: every game's dual cart surveyed for missing program states along Auto's whole ladder, the rungs between
  the presets included (High with shadows Medium, Medium with ambient occlusion off, Low with effects Very Low), from the
  start and switched both ways in play, on GL and WebGPU through romdev: no table lacks a state, so none changed
  (Destructo, Detexto, Pinball, Skate and Towers loaded as a player's host loads them over 600 frames, past their loading
  screens; Ember Throne's seeded runs only: loaded as a player's host it is still building its meshes at frame 2400
  through romdev, where 0.78.25's release cart is too, at the same step); each game's
  self-playing cart 1200 frames and its cart as a player's host loads it, on the release carts through romdev on GL and
  WebGPU, draw with no missing state, skipped draw or GPU error (Ember Throne's self-playing cart only, as above); cart
  smoke.

## 0.78.25

- **Every game on cartwheel-engine 0.126.3** (program tables generated again, unchanged byte for byte). Frame 1200 of
  every game is the same to the bit as 0.78.24's release carts on GL and WebGPU, but for the one Jewels GL pixel by
  1/255 that differs run to run on the release cart too (a GL against WebGPU control caught).
- **Graphics start on Auto.** The engine's default is now Auto at its top rung (High), stepping down only where a
  machine cannot carry it; a player's choice and a host's preferred preset still win. Every game already told Auto
  what counts as play but Lanternfall, which now does too (`cw_quality_auto_measure`, its match in play), so its title
  and menus are not timed: on an unpaced host its title had taken Auto down to Very Low before a match began (through
  romdev with no seed: High stays High on the title now; the old build stepped to Very Low there).
- **The loading screen never stands still**: the engine's bar carries a moving light and, past 1.5 s on one stage, the
  seconds it has taken (Ember Throne's mesh build through romdev, looked at).
- **Tests**: frame 1200 of every game against 0.78.24's release carts on GL and WebGPU; the program survey of every
  dual cart at the default preset on GL and WebGPU finds nothing missing (Pinball, Skate and Towers over 600 frames, so
  their runs as a player's host loads them get past the loading screen; Ember Throne's seeded runs only, its load as a
  player's host outlasting a survey run as 0.78.24's cart's does); cart smoke; cart art and the keys guard (their
  controls caught); prompts; the quality fields of Ember Throne and Lanternfall under a player's load through romdev.

## 0.78.24

- **Pinball, Skate and Towers finish loading on a small machine with a software GPU.** Their loading steps wait on a
  background worker (a playfield's art, the coplanar pass, a map's cut), and a host that runs frames as fast as it can
  (wasmcart's headless player, no vsync) drew thousands of loading screens a second meanwhile. On a 4-thread machine
  with lavapipe those draws took every core (the four llvmpipe threads near 100% each) and the worker got almost none:
  the CI runner's smoke test stopped at Pinball's 35% after 16,000 frames (8 s), where a paced run on the same runner
  loads in under 5 s. A step that only waits on a worker now waits up to 12 ms for it in that frame
  (cop_job_done_within), so a loading frame lasts at least that long while the worker runs: on two cores and four
  threads with lavapipe, Pinball and Skate load inside 1,000 frames and Towers inside 1,500 (before: Pinball still
  loading at 16,000). The bar moves every frame; a finished job returns at once; with no workers the job runs when it
  is started, as before. Nothing the games compute changes.

## 0.78.23

- **Every game on cartwheel-engine 0.122.0** (program tables generated again, unchanged byte for byte; each clustered-light
  state still has its shadowless twin; Tint accepts every WebGPU program; the program survey at the default preset
  finds nothing missing on GL or WebGPU). The engine's nodes write their objects only when a value changed, a bone's
  skeleton row is worked out only when that bone moved, and terrain followers update after the terrain's patches.
  The search for faces sharing a plane, which writes nodes into their objects itself, now tells the engine so
  (cw_node3d_object_touched). The picture: frame 1200 of every game is the same to the bit as 0.78.16's release carts
  on GL and WebGPU, but for two things that come out either way run to run on GL: the night sky behind Ember
  Throne's title (41 pixels by 1/255) and, in one run of three, a dark speck of four pixels in Skate's sky; the
  same with the engine's old ways switched back on (every node written every frame, the old skeleton rule and the
  old follower order) on both APIs; Ember Throne over a moving camera in all nine areas the
  same to the bit as 0.78.16's cart on GL and WebGPU (each area's control caught); Erosion's compared frames and
  title walks the same to the bit.
- **Timing.** The bar is 8.33 ms p95 on the slower test GPU at full clocks and 4.17 ms on the faster at its peak. The
  web player in headless Chromium on the slower GPU (0.78.16's cart against this one, wall p95 / frame CPU p95 in ms,
  the GPU's median clock over the measured frames): GL wood 10.25 / 9.76 to 11.04 / 7.65 (2432, 2405 MHz), start
  12.01 / 11.64 to 9.66 / 8.70 (2513, 2376), meadow 12.58 / 12.13 to 9.93 / 8.89 (2542, 2430), tide 10.17 / 9.74 to
  8.25 / 7.62 (2489, 2401); WebGPU wood 9.96 / 8.97 to 10.45 / 7.82 (GPU 8.21 to 8.27; 2446, 2378), start 11.87 /
  11.19 to 11.13 / 9.89 (2576, 2481), meadow 11.64 / 10.81 to 11.26 / 10.07 (2576, 2470), tide 10.25 / 9.55 to 9.46 /
  8.67 (2539, 2458); Erosion GL 19.25 / 4.88 to 11.34 / 5.22, WebGPU 11.56 / 5.76 to 11.39 / 4.63 (2568 to 2600 MHz).
  The frame's CPU time is down in every Ember Throne area (wood GL 9.76 to 7.65 ms); the wood is now held by the GPU.
  GPU time on the faster GPU at its peak (2260 to 2290 MHz, p95), GL: wood 3.58 to 3.56, start 3.11 to 3.11, meadow
  3.11 to 3.12, spire 3.03 to 3.03, tide 2.61 to 2.62; WebGPU: wood 3.34 to 3.35, start 3.10 to 3.10, meadow 3.06 to
  3.06, spire 2.94 to 2.94, tide 2.62 to 2.61; Erosion GL 3.30 to 3.31, WebGPU 3.18 to 3.18 (every row under 4.17).
- **Tests**: the program survey at the default preset on GL and WebGPU (Destructo's and Detexto's over 400 frames),
  and the full survey of Jewels, Lanternfall, Pinball, Skate, Towers and Erosion; frame 1200 of every game against
  0.78.16's release carts and with the engine's reference modes on GL and WebGPU (a GL against WebGPU control caught);
  Ember Throne's moving camera; Erosion's compared frames, title walks, flash sweep (its strobe controls caught),
  steady camera, run, features, colour (its control caught) and sound; the coplanar scan with both searches (its
  controls caught); cart smoke, cart art, cart version, prompts and the keys guard (their controls caught).

## 0.78.22

- The cart smoke test runs a game still on its loading screen again with four times the frames (up to 24,000), since a
  background job under the loading screen takes the same seconds however few milliseconds each loading frame costs;
  Beatsync's floor goes to 600 frames. 0.78.18 to 0.78.21's release runs stopped at that check (Pinball, Skate and
  Towers were still loading at 1,000 to 1,500 frames on the CI runner), so this is the release that carries their carts.

## 0.78.21

- The cart smoke test runs Pinball, Skate and Towers long enough to get past their loading screens (their coplanar
  passes now run under the loading screen, so they show it for more frames); 0.78.18 to 0.78.20's release runs stopped
  at that check, so this is the release that carries their carts.

## 0.78.20

- **Destructo and Detexto start without a long first frame**: the view's start (each block material with its painted
  textures) is a warm-up step a frame instead of 0.3 to 0.47 s inside the init's frame. Worst loading frames through
  romdev 253 to 209 ms and 259 to 175 ms (what is left is the engine's program compiles).
- **Erosion's canyon build starts in four steps** (the assets, the textures, the sand noise, the rest) instead of one
  of 0.7 s. Worst loading frame 713 to 238 ms.
- Frame 1200 of all three the same to the bit as 0.78.16's release carts on GL and WebGPU.

## 0.78.19

- **Skate never looks locked up while loading or changing parks.** The park's coplanar pass runs on a background worker
  under the loading screen, and a park put in play (the park pick, restart, changing park) loads under the loading
  screen instead of in one frame of 1 to 2.6 s. Worst loading frame through romdev 0.42 s to 0.25 s.
- **Jewels starts quicker.** Its sounds are made in nine warm-up steps instead of in its init (0.39 s to about 0.07 s),
  the glyphs are prepared in quarters, and the gem bake's steps stay near 30 ms a frame, in the same order.
- **Beatsync builds its looks and worlds in a warm-up**, one world (or one layer of one) a frame, instead of 1.2 s of
  building inside its first render.
- Frame 1200 of all three the same to the bit as 0.78.16's release carts on GL and WebGPU (Jewels' one GL pixel by
  1/255 differs run to run on the release cart too).

## 0.78.18

- **Towers never looks locked up while loading or changing maps.** A map's view is built a stage a frame under the
  loading screen; the terrain's cut, the props' coplanar passes and the map's coplanar pass run on background workers;
  the lightmap and the coplanar pass happen inside the load instead of in the first frames of play (about 3 s there),
  and a map chosen in play (the map pick, the next map) loads under the loading screen. Worst loading frame through
  romdev 2.3 s to 0.35 s.
- **Pinball loads without a frame of seconds.** Each table's playfield art is painted once (it was painted nine times)
  on background workers, and each table's coplanar pass runs on one. Worst loading frame 1.8 s to 0.34 s, the load
  6.4 s to 2.8 s.
- coplanar: cop_separate_start / cop_separate_done / cop_separate_finish, the same pass on a background worker.
- Frame 1200 of both games the same to the bit as 0.78.16's release carts on GL and WebGPU.

## 0.78.17

- **Lanternfall never looks locked up while loading.** Its init painted every texture and made every sound in one call,
  which held the first frame for 12 to 22 seconds under "Loading 0%" (the loading screen is drawn only between
  frames). That work is now a warm-up of parts, one a frame under the loading screen: the world, the sounds, each
  mood's music, each material's edges and walls, each region's rock, the small textures, each parallax family (painted
  on the job pool), each creature set and each scenery part, in the order they were always made. Worst loading frame
  through romdev 11.9 s to 0.33 s; frame 1200 the same to the bit on GL and WebGPU.
- **Ember Throne never looks locked up while loading.** Its world build ran in one call, which held one frame for 33
  to 50 seconds under "Loading 0%". It is now a series of stages, one a frame under the loading screen: the setup,
  the land, each builder, each region's merge, the cliffs' rocks some rows a frame, the rest. The coplanar pass (the
  longest part) runs on a worker while the screen keeps drawing, the regions in the same order as before, and the
  stones' and foliage's density maps are made on the job pool. Worst loading frame through romdev 33.5 s to 0.86 s
  (the slowest left are program compiles in the engine's shader phase and the glTF models, one a frame); frame 1200
  the same to the bit on GL and WebGPU, and a player's load builds the same world as a test's (the same moved vertices
  and nodes).
- The coplanar pass times itself by the wall clock (it read 0 ms in a cart, where the frame's clock stands still), and
  carries profiler scopes (cop.separate, cop.separate_model).

## 0.78.16

- **Every game on cartwheel-engine 0.120.0** (program tables generated again, unchanged byte for byte; each clustered-light
  state still has its shadowless twin; Tint accepts every WebGPU program). The engine draws the terrain's layers from
  BC7 blocks where the device samples BC7 in hardware, culls ahead and lets the game keep the world matrices of any
  still subtree. The picture: frame 1200 of every game is the same to the bit as 0.78.15's release carts on WebGPU, and
  on GL but for the night sky behind Ember Throne's title (113 to 120 pixels by 1/255) and one Jewels pixel by 1/255,
  both of which come out either way run to run (the same cart twice differs there, 0.78.15's included); each dev
  cart's frame is the same as its release cart's but for the same two. Erosion's compared frames and title walks are
  the same to the bit.
- **Ember Throne's ground in BC7.** Only Ember Throne draws a terrain. With CW_TEST_TERRAIN_BC=0 (the layers as RGBA8)
  this build's cart is the same to the bit as 0.78.15's over a moving camera in all nine areas on GL and WebGPU, and at
  frame 1200; the difference is the block compression alone. Against RGBA8 over the same moving camera (GL, six
  frames an area): the wood PSNR 58.5 to 59.2 dB (7.4 to 8.7% of pixels touched, 0.4 to 0.5% by more than 2/255),
  the start and the meadow 54.0 to 55.1 dB (1.3 to 1.8% over 2/255), the heights 56.3 to 64.8, under the mountain 52.9
  to 53.7, the spire 47.5 to 50.2, the thornwood 45.0 to 59.1, the tide 44.6 to 47.2 and the throne room 45.5 to
  47.6 dB (up to 10.8% of pixels over 2/255 and 0.16% over 10/255 where the paving fills the frame); a single pixel
  differs by up to 203/255 on an edge. In the web player, where BC7 is drawn on GL and WebGPU, frame 900 where play
  starts: 55.5 dB, 13.2% of pixels touched, 1.2% over 2/255, none over 36/255. At full size the cobbles and paths look
  the same: the blocks shift a stone's shading by a step or two.
- **Ember Throne keeps its still world's matrices.** The eight region nodes (the merged buildings, the kit's pieces,
  the props, the tree tiles, the cliffs' rocks, the lamps and the flames: 2,663 objects) are kept world-static
  (cw_render3d_set_world_static), so the engine's once-a-view update of the scene's world matrices leaves them alone;
  a gate, a door, a chest's lid and a lever's arm move through their nodes, which bring themselves up to date. The
  search for faces sharing a plane, which writes every node into its object when a figure's model is laid apart,
  now brings what it moves up to date as the engine's node write does (a chest's lid opened in that tick kept an old
  matrix: caught by the new check). tests/emberthrone-still.mjs: over a moving camera in all nine areas and with every
  door, gate, chest, lever, cracked wall and pickup shown shut and open, the frames are the same to the bit as the
  engine's whole update (ADV_PROBE_WORLD_ENGINE=1) on GL and WebGPU, and no kept matrix differs from what a whole
  update gives; its controls (a part lifted through three.c with no update, two frames of one run) fail as they must.
  In the wood the engine's world update fell from 0.27 to 0.04 ms a frame and three.c's matrix updates from 0.44 to
  0.17 ms (the web player's main thread, sampled over 480 frames).
- **Timing.** The bar is 8.33 ms p95 on the slower test GPU at full clocks and 4.17 ms on the faster at its peak.
  The web player in headless Chromium on the slower GPU at a player's clocks (one run each, 0.78.15's cart against
  this one, wall p95 / frame CPU p95 in ms, the GPU's median clock over the measured frames): GL wood 13.13 / 12.50 to
  14.53 / 13.78 (2587, 2490 MHz), start 15.17 / 14.67 to 13.48 / 12.58 (2557, 2488), meadow 13.38 / 12.91 to 12.37 /
  11.95 (2558, 2484), spire 9.88 / 9.42 to 9.98 / 9.42 (2519, 2487), tide 11.71 / 11.15 to 10.06 / 9.63 (2517, 2580),
  thornwood 8.14 / 7.70 to 8.28 / 7.61 (2393, 2401), throne room 8.31 / 7.70 to 8.00 / 7.30 (2408, 2343), under the
  mountain 8.69 / 8.29 to 8.08 / 7.44 (2502, 2446), heights 8.25 / 7.80 to 8.02 / 7.59 (2474, 2447); WebGPU wood 14.27
  / 12.65 to 11.09 / 9.77 (GPU 9.31 to 8.30; 2439, 2446), start 14.33 / 13.57 to 12.15 / 11.33 (2600, 2578), meadow
  14.12 / 13.13 to 11.95 / 11.20 (2600, 2552), spire 11.10 / 10.02 to 8.78 / 7.73 (2517, 2454), tide 10.89 / 10.12 to
  10.11 / 9.38 (2563, 2548), thornwood 9.25 / 8.53 to 8.13 / 7.43 (2560, 2444), throne room 8.97 / 8.20 to 7.79 / 6.93
  (2482, 2453), under the mountain 9.12 / 8.17 to 8.12 / 7.03 (2508, 2421), heights 8.87 / 8.29 to 7.81 / 7.12 (2557,
  2433); Erosion GL 23.62 / 4.28 to 19.41 / 4.92, WebGPU 11.29 / 5.48 to 11.39 / 4.85 (2600 MHz). The thornwood, the
  throne room, under the mountain and the heights meet the bar on both APIs (GL thornwood within 0.05 ms); the wood,
  the start, the meadow, the tide, the spire and Erosion do not: the frame there is the main thread's. GPU time on
  the slower GPU at a fixed 2600 MHz (p95), GL: wood 10.54 to 10.43, start 9.35 to 9.25, meadow 9.37 to 9.30, spire
  9.38 to 9.65, tide 8.44 to 8.25, thornwood 7.27 to 7.26, throne room 7.63 to 7.50, under 7.58 to 7.51, heights 6.83
  to 6.72; WebGPU: wood 9.51 to 9.57, start 9.35 to 9.17, meadow 9.05 to 9.21, spire 8.75 to 8.90, tide 8.09 to 8.11,
  thornwood 7.77 to 7.73, throne room 7.83 to 7.84, under 7.98 to 8.11, heights 6.86 to 6.85; Erosion GL 9.13 to 9.22,
  WebGPU 9.56 to 9.50. On the faster GPU at its peak (2270 to 2300 MHz), GL: wood 3.61 to 3.58, start 3.18 to 3.10,
  meadow 3.18 to 3.12, spire 3.10 to 3.04, tide 2.69 to 2.62, thornwood 2.27 to 2.20, throne room 2.43 to 2.35, under
  2.53 to 2.48, heights 2.23 to 2.20; WebGPU: wood 3.36 to 3.35, start 3.11 to 3.10, meadow 3.08 to 3.07, spire 2.96
  to 2.94, tide 2.63 to 2.62, thornwood 2.26 to 2.26, throne room 2.39 to 2.38, under 2.44 to 2.44, heights 2.10 to
  2.10; Erosion GL 3.31 to 3.30, WebGPU 3.17 to 3.17 (every row under 4.17).
- **Tests**: new: tests/emberthrone-still.mjs. This release's checks: the program survey of every game's cart on GL
  and WebGPU with nothing missing (Destructo's and Detexto's over 400 frames); frame 1200 of every game against
  0.78.15's release carts and against this commit's dev carts on GL and WebGPU (a GL against WebGPU control caught),
  and Ember Throne's and Beat Sync's with the RGBA8 layers; the coplanar scan of every Towers map, Ember Throne's
  world, Skate's parks and Pinball's tables with both searches compared (its controls caught); Ember Throne over a
  moving camera in all nine areas against 0.78.15's cart (each area's moving-camera control caught), the still world
  check, its gates (journey, controls, story, story skip, reactive, boss intro), the blade trail on GL and WebGPU and
  the lock-on framing (their controls caught), the motion check, the steady camera (its controls caught), the
  grounding check (its four controls caught), the load check and the detail-level check on GL and WebGPU (their
  controls caught); the hair check measures the same as 0.78.15's cart (the wayfarer, the warden and the Ember King
  pass; the lancer's coat and the Tidecaller's robe miss their bars as they did); cart smoke, cart art, prompts and
  the keys guard (their controls caught); Erosion on GL and WebGPU: the flash sweep of the lap and the falls (their
  strobe controls caught), the steady camera (its shake controls caught), the grounding check (its control caught),
  the newcomer's lap with no falls, every course's features, colour on a player's load of this build's cart and of
  0.78.15's release cart (its control caught), and sound on GL (its controls caught).

## 0.78.15

- **Every game on cartwheel-engine 0.117.10** (program tables generated again for its lighting programs; the six
  tables with clustered-light states, Destructo's, Detexto's, Ember Throne's, Pinball's, Skate's and Towers', gain
  the shadowless twin of each, which the engine draws with where no clustered light casts a shadow; Tint accepts every
  WebGPU program). The engine finds a pixel's clustered lights with a mask and a shift, anti-aliases with texel loads,
  uploads WebGPU's motion-vector atlas once a frame, draws WebGPU's sun disk in the open pass and draws alpha-tested
  cards after the depth prepass with an equal depth test. The picture: frame 1200 of every game is the same to the
  bit as 0.78.14's release carts on WebGPU, and on GL but for one Jewels pixel by 1/255 (this build's dev and
  release carts agree on it) and the night sky behind Ember Throne's title, which on GL comes out one of two ways run
  to run, 113 pixels apart by 1/255 each (0.005% of the frame): 0.78.14's cart gave both in two runs and so did this
  one, so the sky is no change. Each dev cart's frame is otherwise the same to the bit as its release cart's on GL
  and WebGPU. Ember Throne's moving camera over the wood and the meadow is the same to the bit as
  0.78.14's cart on GL and WebGPU; Erosion's title walks are the same to the bit and its compared frames the same in
  99.9% of their pixels, none over 16/255.
- **Ember Throne loads in under half the time.** Laying apart the faces that share a plane (games/common/coplanar.c)
  searched every pair of faces in each cell of its grid, and the regions' crowded cells made that search about four
  fifths of the world's build: on a host short of processor time the load ran past the five minutes a program survey
  waits for it (the survey's Very Low run was the one caught; the preset had no part in it: alone, the old cart loads
  in 68 s at High, 69 s at Very Low and 68 s at Low). The search now sorts a crowded cell's faces by the way they face
  and tests a face against those facing its way or the opposite way only. It finds the same pairs in the same order:
  COPLANAR_PAIRS_CHECK=1 runs both searches on every set of faces and stops on a difference (Ember Throne's 118
  searches natively and in the cart, every Towers map, Skate's parks and Pinball's tables), and COPLANAR_PAIRS_OLD=1
  is the old search alone. To the first frames, 0.78.14's release cart against this one: in headless Chromium 86 to
  100 s against 36 to 37 s on WebGPU and 89 to 98 s against 37 to 46 s on GL; on romdev (GL) 76 to 85 s against 30
  to 44 s; the native build 41 to 42 s with the old search against 17 to 20 s. The other games that use the
  separation (Destructo, Detexto, Towers, Skate, Pinball) get the same search.
- **Ember Throne does less on the main thread with the same picture.** The figures' detail levels were picked for
  every figure made, every frame, and each pick brings every bone of the figure up to date, about a hundred objects;
  most figures are hidden (out of range). Only the shown figures are picked now, and a hidden one the tick it is
  shown again, from the camera and the figure as the frame before would have read them: 389 picks over 240 frames in
  the wood against 3600, 1363 against 8160 in the meadow, 960 against 6960 in the thornwood, 1054 against 1680 at
  the spire, and the frames are the same to the bit as with every figure picked every frame on GL and WebGPU
  (ADV_PROBE_LOD_ALL=1 the old way; debug field view.lod_picks). In the web player this was 0.3 ms of the wood's
  frame and 0.6 ms where play starts, of 11 to 15 ms; the rest of the frame is the engine's own work.
- **Ember Throne GPU time** (p95, 0.78.14's cart against this one, interleaved, one round each). On the faster test
  GPU at its peak clocks, GL: wood 3.92 to 3.60 ms, start 3.30 to 3.17, meadow 3.33 to 3.18, spire 3.33 to 3.09, tide
  2.78 to 2.67, thorn 2.34 to 2.27, king 2.51 to 2.41, under 2.61 to 2.52, heights 2.28 to 2.22; WebGPU: wood 3.73 to
  3.36, start 3.21 to 3.11, meadow 3.19 to 3.08, spire 3.22 to 2.95, tide 2.67 to 2.62 (every area under 4.17). On
  the slower test GPU at a fixed 2600 MHz, GL: wood 12.47 to 11.32, start 10.80 to 10.22, meadow 10.80 to 10.34,
  spire 10.95 to 10.02, tide 9.16 to 8.67, thorn 7.94 to 7.78. A player's frame there (the web player in headless
  Chromium, uncapped, the GPU at its own clocks, every processor thread free) is still bound by the main thread: GL
  wood 12.8 to 12.5 ms mean (p95 16.5 to 17.1), start 12.6 to 12.2 (p95 16.0 to 14.6).
- **Tests**: new: tests/emberthrone-load.mjs (the cart's load under a bound, both searches the same, and the old
  search alone against 1.5 times this run's load, which it fails as it must: 74.7 s against 31.4 s) and
  tests/emberthrone-lod.mjs (the shown-figure picks against every figure every frame: the same frames, fewer picks;
  its two-frame control differs as it must). This release's checks: the program survey of every game's cart on GL
  and WebGPU with nothing missing, every preset and every switch between presets, Ember Throne's Very Low run
  included (Destructo's and Detexto's surveyed over 400 frames: a player's load of either is still on its loading
  screen at 120); frame 1200 of every game against 0.78.14's release carts and against this commit's dev carts on GL
  and WebGPU (a GL against WebGPU control caught); the coplanar scan of every Towers map, Ember Throne's world,
  Skate's parks and Pinball's tables with both searches compared (its controls caught); Ember Throne's wood and
  meadow over a moving camera against 0.78.14's cart on GL and WebGPU (its moving-camera control caught), its gates
  (journey, controls, story, story skip, reactive, boss intro), the blade trail on GL and WebGPU and the lock-on
  framing (their controls caught), the motion check, the steady camera (its controls caught) and the grounding check
  (its four controls caught); cart smoke, cart art, prompts and the keys guard (their controls caught); Erosion on GL
  and WebGPU: the flash sweep of the lap and the falls (their strobe controls caught), the steady camera (its shake
  controls caught), the grounding check (its control caught), the newcomer's lap with no falls, every course's
  features, colour on a player's load of this build's cart and of 0.78.14's release cart (its control caught), and
  sound on GL (its controls caught).

## 0.78.14

- **Every game on cartwheel-engine 0.117.8** (program tables generated again, unchanged; Tint accepts every WebGPU
  program). The engine's GL path makes about two fifths fewer WebGL calls a frame and the web player keeps at most
  three GL frames in flight; its occlusion queries now answer the same on GL and WebGPU (no game here turns them on).
  Frame 1200 of every game is the same to the bit as 0.78.13's release carts on GL and WebGPU but for one Jewels pixel
  by 1/255 on GL, now the same as its dev cart; Erosion's compared frames and title walks are the same too. Ember
  Throne's moving camera over the wood is the same to the bit on both APIs and over the meadow on WebGPU; on GL two of
  the meadow's six shots differ on grass edges under the anti-aliasing (0.015% of the pixels at most, up to 26/255),
  the same picture (two runs of this build give the same frames to the bit).
- **Ember Throne GPU time** (p95, v0.78.13's cart against this one, interleaved): on the faster test GPU at its peak
  clocks every area as before (GL wood 3.92 to 3.90 ms, WebGPU wood 3.72 to 3.72, every area under 4.17); on the
  slower test GPU at a fixed 2600 MHz GL wood 11.79 to 11.68, start 10.30 to 10.22, meadow 10.32 to 10.24, spire 10.03
  to 10.29, tide 8.53 to 8.56, WebGPU wood 10.45 to 10.61, start 9.54 to 9.50, meadow 9.59 to 9.58, spire 9.24 to 9.44,
  tide 8.12 to 8.11 (one round each: within its noise). A player's frame there (the web player in headless Chromium,
  uncapped, the GPU at its own clocks, 2350 to 2600 MHz) is bound by the processor it shares with the GPU: wood 11.5 to
  11.6 ms on GL and 18.5 to 18.6 on WebGPU, spire 9.9 to 9.7 and 15.0 to 14.4. **Erosion** the same (faster test GPU
  GL 3.35 to 3.35 ms, WebGPU 3.18 to 3.18; slower GL 8.93 to 8.97, WebGPU 9.67 to 9.82).
- **Tests**: this release's checks: the program survey of every game on GL and WebGPU (nothing missing), frame 1200
  of every game against 0.78.13's release carts and against this commit's dev carts on GL and WebGPU (a GL against
  WebGPU control caught), Ember Throne's wood and meadow over a moving camera against 0.78.13's cart on GL and WebGPU
  (its moving-camera control caught), its gates (controls, story, story skip, reactive, boss intro), the blade trail on
  GL and WebGPU and the lock-on framing, the motion check, the steady camera (its controls caught) and the grounding
  check (its controls caught), cart smoke, cart art, prompts and the keys guard (their controls caught); Erosion on GL
  and WebGPU: the flash sweep of the lap and the falls (their strobe controls caught), the steady camera (its shake
  controls caught), the grounding check (its control caught), the newcomer's lap with no falls, every course's
  features, colour on a player's load of this build's cart and of 0.78.13's release cart (its control caught), and
  sound on GL (its controls caught).

## 0.78.13

- **Every game on cartwheel-engine 0.117.5** (program tables generated again, unchanged; Tint accepts every WebGPU
  program). The engine's release carts now compute what its dev carts and native builds compute: the ThinLTO link of
  a release cart had turned the loop vectorizer back on, which miscompiled some loops. Two games' pictures change
  where that reached them, each now the same to the bit as a dev cart of the same commit: **Skate** (its generated
  textures: 61 pixels at frame 1200, its texture hash now 534662009 as in a dev cart, where 0.78.12's release cart had
  317137375) and **Jewels** (one pixel by 1/255 at frame 1200 on GL). Every other game's frame 1200 is the same to the
  bit as 0.78.12's release cart on GL and WebGPU, and Erosion's compared frames and title walks too.
- **Ember Throne does less on the main thread with the same picture**: the bones read every tick (each figure's head,
  chest and hands for the director, the weapon in the hand, the keepers' heads) are found once when a figure is made
  instead of searched for by name through the whole figure each tick, and each is brought up to date along its own
  chain from the chest, not with every bone below it. The positions are the ones the old walk from the root gave:
  frame 1200, the wood and the meadow over a moving camera, and the Thornwarden's scene through the director's shots
  are the same to the bit as 0.78.12's code on GL and WebGPU. Main-thread time a frame on the faster test GPU at its
  peak clocks, one cart with the old lookups switched back on against the new, interleaved: GL start 8.03 to
  7.96 ms, WebGPU start 11.52 to 11.48 (the meadow's runs too disturbed by other work on the test machine to read).
  GPU time p95 the same on both test GPUs at their peak clocks (faster GL wood 3.92 to 3.93 ms, WebGPU wood 3.72 to
  3.72; slower GL wood 11.88 to 11.89, WebGPU wood 10.45 to 10.46).
- **Erosion**: the same frames and the same GPU time (the bot's lap of Ember Slot, two rounds at peak clocks: p95 on
  the faster test GPU GL 3.36 to 3.35 ms, WebGPU 3.18 to 3.17; on the slower GL 9.19 to 9.16, WebGPU 9.79 to 9.63).
- **Tests**: this release's checks: the program survey of every game on GL and WebGPU (nothing missing), frame 1200
  of every game against 0.78.12's release carts and against this commit's dev carts on GL and WebGPU (a GL against
  WebGPU control caught), Ember Throne's wood and meadow over a moving camera against 0.78.12's cart on GL and WebGPU
  (its moving-camera control caught), its gates (journey, controls, story, story skip, reactive, boss intro), the
  blade trail on GL and WebGPU and the lock-on framing (their controls caught), the motion check, the steady camera
  (its controls caught) and the grounding check (its controls caught), cart smoke, cart version, cart art, prompts
  and the keys guard (their controls caught); Erosion on GL and WebGPU: the flash sweep of the lap and the falls
  (their strobe controls caught), the steady camera (its shake controls caught), the grounding check (its control
  caught), the newcomer's lap with no falls, every course's features, colour on a player's load of this build's cart
  and of 0.78.12's release cart (its control caught), and sound on GL (its controls caught).

## 0.78.12

- **Every game on cartwheel-engine 0.117.2** (program tables generated again for the engine's changed lighting
  programs, the same states in every table; Tint accepts every WebGPU program). Frame 1200 of every game is the same
  to the bit as 0.78.11's release cart on GL and WebGPU, and Erosion's compared frames and title walks too (Skate's
  but for 61 pixels of its generated textures, which a release build makes a little differently from the build the
  check ran).
- **Ember Throne does less on the main thread with the same picture**: the figures (the heroes, the foes, the guide
  and the keepers) hang off eight top nodes of their own whose world matrices the game keeps, bringing up to date only
  the figures shown, where the engine walked every bone of every figure each frame, most of them hidden. Frame 1200
  and the wood and the meadow over a moving camera are the same to the bit as 0.78.11's on GL and WebGPU. CPU time a
  frame on the faster test GPU at its peak clocks, 0.78.11's cart and this one interleaved in the same hold: WebGPU
  start 11.89 to 10.99 ms, under 6.44 to 5.91, heights 6.33 to 5.90, thorn 6.17 to 5.83; GL thorn 5.33 to 5.05,
  under 5.19 to 4.83, heights 5.11 to 4.85; GPU time p95 the same or a little lower (GL wood 3.94 to 3.92 ms, WebGPU
  wood 3.78 to 3.77, under 2.56 to 2.53). On the slower test GPU at its peak clocks, GL p95 wood 11.70 to 11.54 ms,
  start 10.23 to 10.07, meadow 10.20 to 10.13, spire 10.12 to 10.02.
- **Erosion**: the same frames, and the same GPU time (the bot's lap of Ember Slot, two rounds at the faster test
  GPU's peak clocks: p95 GL 3.36 to 3.36 ms, WebGPU 3.18 to 3.19).
- **Tests**: this release's checks: the program survey of every game on GL and WebGPU (nothing missing), frame 1200
  of every game against 0.78.11's release carts on GL and WebGPU (a GL against WebGPU control caught), Ember Throne's
  wood and meadow over a moving camera against 0.78.11's cart on GL and WebGPU (its moving-camera control caught),
  its gates (journey, controls, story, story skip, reactive, boss intro), the blade trail and the lock-on framing
  (their controls caught), the motion check, the steady camera (its controls caught) and the grounding check (its
  controls caught), cart smoke, cart version, cart art, prompts and the keys guard (their controls caught); Erosion
  on GL and WebGPU: the flash sweep of the lap and the falls (their strobe controls caught), the steady camera (its
  shake controls caught), the grounding check (its control caught), the newcomer's lap with no falls, every course's
  features (each control caught), colour on a player's load of this build's cart and of 0.78.11's release cart (its
  control caught), and sound on GL (its controls caught).

## 0.78.11

- **Every game on cartwheel-engine 0.117.0** (program tables generated again for the engine's changed render and
  terrain programs, the same states in every table; Tint accepts every WebGPU program). Every game but Ember Throne
  draws the same frames to the bit on GL and WebGPU, Erosion included (its frames at 1200, 1500, 1960 and 2000 and the
  title's walk on each course).
- **Ember Throne runs faster with the same picture**: the engine batches GL's motion-vector uploads, draws GL's depth
  prepass of alpha-tested and skinned meshes without their lighting, makes the near terrain's texture blend cheaper a
  pixel and does less on the main thread. Frame 1200 differs in 0.006% of pixels on GL by at most 1/255 and not at all
  on WebGPU; in the wood and the meadow with the camera moving at most 0.0003% of pixels differ by more than 2/255
  (at most 4/255). GPU time a frame at 1920x1080, p95 at the faster test GPU's peak clocks, 0.78.10's cart and this
  one interleaved in the same hold: GL wood 4.29 to 3.93 ms, start 3.61 to 3.32, meadow 3.63 to 3.33, spire 3.59 to
  3.36, tide 2.94 to 2.77, thorn 2.57 to 2.36, king 2.74 to 2.54, under 2.88 to 2.65, heights 2.46 to 2.29; WebGPU
  the same GPU time (wood 3.73 to 3.73, thorn 2.31 to 2.33, heights 2.15 to 2.14) with less CPU time a frame (wood
  11.90 to 9.57 ms, start 13.54 to 11.69, spire 8.62 to 7.45). On the slower test GPU at its peak clocks, GL wood
  12.68 to 12.25 ms, start 10.73 to 10.35, meadow 10.63 to 10.48, spire 10.66 to 10.25.
- **Erosion**: the same frames, and the same GPU time (the bot's lap of Ember Slot, two rounds at the faster test
  GPU's peak clocks: p95 GL 3.36 to 3.35 ms, WebGPU 3.19 to 3.18).
- **Tests**: this release's checks: the program survey of every game on GL and WebGPU (nothing missing), frame 1200
  of every game against 0.78.10's release carts on GL and WebGPU (a GL against WebGPU control caught), Ember Throne's
  wood and meadow over a moving camera against 0.78.10's cart on GL and WebGPU (its moving-camera control caught),
  cart smoke, cart version, cart art, prompts and the keys guard (their controls caught); Erosion on GL and WebGPU:
  the flash sweep of the lap and the falls (their strobe controls caught), the steady camera (its shake controls
  caught), the grounding check (its control caught), the newcomer's lap with no falls, every course's features (each
  control caught), colour on a player's load of this build's cart and of 0.78.10's release cart (its control caught),
  and sound on GL (its controls caught).

## 0.78.10

- **Every game on cartwheel-engine 0.113.0** (program tables generated again: Beat Sync's and Ember Throne's for the
  engine's new near-terrain program, the same states; the rest unchanged; Tint accepts every WebGPU program). Every
  game but Ember Throne draws the same frames to the bit on GL and WebGPU, Erosion included (its frames at 1200, 1500,
  1960 and 2000 and the title's walk on each course).
- **Ember Throne runs faster with the same picture**: the engine's ambient occlusion is now filtered inside its
  temporal pass (one full-frame pass less), the near terrain draws a lighter program where its texture rotations
  agree, and the sky is shaded only where it shows. Frame 1200 differs in 0.26% of pixels on GL (at most 3/255) and
  0.23% on WebGPU (at most 5/255); in the wood with the camera moving the mean difference is 0.4 to 0.8/255, at the
  edges of grass and leaves. GPU time a frame at 1920x1080, p95 at the faster test GPU's peak clocks, 0.78.9's cart
  and this one interleaved in the same hold, two rounds: GL wood 4.78 to 4.28 ms, start 4.03 to 3.61, meadow 4.05 to
  3.62, spire 4.10 to 3.59, tide 3.46 to 2.95, thorn 3.18 to 2.57, king 3.44 to 2.74, under 3.39 to 2.88, heights
  2.98 to 2.46; WebGPU wood 4.17 to 3.72, start 3.70 to 3.20, meadow 3.67 to 3.17, spire 3.85 to 3.21, tide 3.30 to
  2.65, thorn 3.18 to 2.31, king 3.41 to 2.48, under 2.94 to 2.53, heights 2.69 to 2.16. On the slower test GPU at its
  peak clocks, GL wood 13.80 to 12.15 ms and start 12.08 to 10.37 (one round).
- **Erosion**: the same frames, and the same GPU time within its run-to-run spread (the bot's lap of Ember Slot,
  median of three rounds at peak clocks: on the faster test GPU p95 GL 3.35 to 3.35 ms, WebGPU 3.16 to 3.18; on the
  slower GL 9.05 to 9.21, WebGPU 9.66 to 9.75).
- **Tests**: this release's checks: the program survey of every game on GL and WebGPU (nothing missing), frame 1200
  of every game against 0.78.9's release carts on GL and WebGPU, Ember Throne's wood over a moving camera against
  0.78.9's cart on GL and WebGPU, cart smoke, cart version, cart art, prompts and the keys guard (their controls
  caught); Erosion on GL and WebGPU: the flash sweep of the lap and the falls (their strobe controls caught), the
  steady camera (its shake controls caught), the grounding check (its control caught), the newcomer's lap with no
  falls, every course's features (each control caught), colour on a player's load (its control caught), and sound on
  GL (its controls caught).

## 0.78.9

- **Every game on cartwheel-engine 0.109.0** (program tables generated again, unchanged; Tint accepts every WebGPU
  program). Every game but Erosion draws the same frames to the bit on GL and WebGPU.
- **Erosion**: its pools of sun on the sand read as warm sunlit sand with its grain, where they were flat white. Erosion
  now turns on the engine's local highlight compression (`cw_pipeline_set_scene_highlight_compression`, pivot 3, ratio
  0.05, edge 1 stop, saturation 1) and its detail gain (`cw_pipeline_set_scene_highlight_detail`, 6), set once in
  `post_install`; its own highlight roll-off is unchanged and runs after the compression. A pool many times white is
  brought down as a region, keeps the sand's colour and shows its grain; a wall in the sun, just over the pivot, keeps
  its own. On the bot's lap of Ember Slot, against 0.78.8's cart, the pools change and the rest hardly does: outside
  the pools at most 0.62% of a frame's pixels differ by more than 2/255 and 0.05% by more than 10/255 (in the shading
  of a far sunlit wall); the steel ball's glint is a little warmer. On the title's walk the brightest walls, which were
  near white, now show their colour and lamination too. EROSION_HIGHLIGHT_COMPRESSION=0 leaves it off (development).
  GPU time a frame at 1920x1080 on the bot's lap of Ember Slot (median of three rounds, 0.78.8's cart and this one in
  the same hold, full clocks): on the faster test GPU at its peak clocks p95 GL 3.34 to 3.36 ms, WebGPU 3.15 to 3.16
  (means 2.40 to 2.42, 2.22 to 2.23); on the slower GL 9.48 to 9.21, WebGPU 10.53 to 10.73 (means 7.03 to 7.01, 7.63
  to 7.65), within its run-to-run spread.
- **Tests**: this release's checks: the program survey of every game on GL and WebGPU (nothing missing), frame 1200
  of every game against 0.78.8's release carts on GL and WebGPU, cart smoke, cart version, cart art, prompts and the
  keys guard (its control caught); Erosion on GL and WebGPU: the flash sweep of the lap and the falls (their strobe
  controls caught), the steady camera (its shake controls caught), the grounding check (its control caught), the
  newcomer's lap with no falls, every course's features (each control caught), colour on a player's load (its control
  caught), and sound on GL (its controls caught).

## 0.78.8

- **Every game on cartwheel-engine 0.107.0** (program tables generated again, unchanged; Tint accepts every WebGPU
  program). Every game but Erosion draws the same frames to the bit.
- **Erosion** runs a little faster with the same picture. The shadow maps now draw every chunk of the walls at its full
  detail (the visibility manager's `shadow_lod` FULL, new in the engine), whatever level the camera drew it at, so a
  coarser far chunk never moves a shadow and the sun's held map keeps the spots of sun it always had. With that the
  walls' coarser levels are simplified by their shape alone (`cw_procedural_lod_desc` normal and colour weights at
  their defaults of 0, where 0.78.5 kept 0.5 to keep the sun spots in place). The held map and the culling of shadow
  casters under it (`cull_held_casters`) are as before. On fixed cameras along all three courses, against 0.78.5's
  release cart, the sun spots are where they were and at most 600 pixels of a frame (0.03%) differ by more than
  16/255, in the shading of far walls. GPU time a frame at 1920x1080 on the bot's lap of Ember Slot (p95, three rounds,
  0.78.7's Erosion on engine 0.106.0 against this one in the same hold): on the faster test GPU 4.86 to 4.69 ms on GL
  and 4.82 to 4.62 on WebGPU; on the slower 18.43 to 17.81 on GL and 18.87 to 18.34 on WebGPU.
- **Tests**: this release's Erosion checks on GL and WebGPU: the flash sweep of the lap and the falls (their strobe
  controls caught), the steady camera (its shake controls caught), the grounding check (its control caught), the
  newcomer's lap with no falls, every course's features (each control caught), colour on a player's load (its control
  caught), the program survey of every game (nothing missing), prompts, the keys guard (its control caught), cart art,
  cart smoke, and sound on GL (its controls caught).

## 0.78.7

- **Ember Throne** runs faster in its green hollow and meadow: the depth pass now runs there too. Ember Throne used to
  leave it off in the meadow, where drawing the open sward of grass tufts, turf and figures a second time cost more than
  the shading it saved; since the engine's scene pass stopped writing depth again for what the prepass drew (0.105.0),
  the grass and leaf cards are depth tested before they shade and the pass pays for itself there as well. The same
  picture. GPU time a frame at 1920x1080 High (p95) on the slower test GPU: where play starts 20.46 to 18.20 ms on WebGPU
  and 23.43 to 20.33 on GL, the meadow 21.14 to 18.49 and 24.01 to 20.24; on the faster test GPU where play starts 6.10
  to 5.71 and 6.41 to 5.91.

## 0.78.6

- **Ember Throne** runs a little faster in its leafiest places, and its far trees look fuller. Its foliage levels now
  keep the leaf cards seen most from outside the plant (`tools/card-visibility.mjs`: rays from each card's solid
  texels in 120 directions round the plant, tested against the other cards' leaves), where they kept the cards
  lying farthest out in the plant's bounds, which left hollows under a bush's skirt and branches showing through a
  far crown. A bush is now its seen 75% of cards from 25 m, still casting its shadow (the Bushes layers'
  cast_shadow_lods), and its seen 15% from 40 m; the middle and far crowns keep the same counts of better-chosen cards.
  GPU time a frame at 1920x1080 High (p95) on the slower test GPU: the glowcap wood 21.31 to 20.97 ms on WebGPU and
  25.29 to 25.03 on GL; the spire's downs 22.38 to 21.99 on GL (WebGPU the same).

## 0.78.5

- **Erosion** runs faster on the engine's new tools, with the same picture:
  - the canyon's walls are drawn in chunks with distance levels of detail (cw_mesh3d_set_procedural_lod): near, each
    chunk is the wall's own triangles to the bit; far, a coarser level whose error stays within a pixel on screen, its
    shading and its baked light kept close (normal and colour weights 0.5). A visibility manager picks each chunk's
    level and culls the chunks out of view, and, since the sun's shadow map is drawn once a course and held, culls
    the shadow casters too while it is held (cull_held_casters);
  - the exposure meter adds its 32 x 18 points in stages, a row at a time, where one fragment read them all twice
    (0.07 to 0.03 ms on the faster test GPU).
  On fixed cameras along all three courses at most 16 pixels of a frame differ, by at most 10/255. GPU time a frame at
  1920x1080 on the bot's lap of Ember Slot (p95), in one hold with the 0.78.4 picture on the same engine: on the faster
  test GPU 5.05 to 4.87 ms on GL and 5.25 to 4.82 on WebGPU; on the slower 19.2 to 18.4 on GL and 19.7 to 18.9 on
  WebGPU.
- **Tests**: this release's Erosion checks on GL and WebGPU: the flash sweep of the lap and the falls (their strobe
  controls caught), the steady camera (its shake controls caught), the grounding check (its control caught), the
  newcomer's lap with no falls, every course's features (each control caught), the program survey (nothing missing),
  prompts, the keys guard (its control caught), cart art, cart smoke, sound and colour (their controls caught).

## 0.78.4

- **Erosion**'s falling stone looks like a piece of the canyon, not a placeholder: a block of the upper sandstone, its
  faces nearly flat and its edges and corners rounded by the weather, one corner broken off, smooth shaded (a fine
  grid of a few thousand triangles, where 0.78.2's was a few hundred flat facets). Its own surface
  (`shaders/erofall.mjs`) lays fine laminae across it with a darker parting every few beds, its grain and a little
  iron, all fixed to the stone as it tumbles; it is still lit by the walls' light at the height it has reached, its top
  towards the crack overhead and its underside in its own shade, and still paler than the wall it falls past. The grit
  above it is chips of the same stone. The shadow that warns of it, the dust where it lands and the thud through the
  pad are as they were; the camera never shakes. The program tables trade the stone's two old states for two of the
  new surface (43 states; Tint accepts every WebGPU program).
- **Tests**: this release's Erosion checks on GL and WebGPU: the flash sweep of the lap and the falls (their strobe
  controls caught), the steady camera (its shake controls caught), the grounding check (its control caught), the
  newcomer's lap with no falls, every course's features (each control caught), the program survey (nothing missing,
  during a rockfall too), prompts, the keys guard (its control caught), cart art, cart smoke, sound and colour (their
  controls caught).

## 0.78.3

- **Every game** moves to cartwheel-engine 0.106.0 (was 0.105.0). The engine adds distance levels of detail for
  procedural meshes (cw_mesh3d_set_procedural_lod) and lets the visibility manager cull shadow casters while a game
  holds its shadow maps (cull_held_casters). Both are opt-in and no game turns them on in this release, so nothing
  changes for players. Every game's frame 1200, GL and WebGPU, is the same to the bit as on 0.78.2 (0.78.1 for the
  games 0.78.2 left alone). The program tables were generated again and are unchanged; Tint accepts every WebGPU
  program.
- **Tests**: this release's checks: every game's cart smoke, art, version, prompts and the keys guard (its control
  caught); the program survey of every cart on GL and WebGPU finds no missing state (Destructo's and Detexto's
  player-style runs still outrun their loading screens on the survey host, as before).

## 0.78.2

- **Erosion**'s falling stones are easy to see while they fall: each is a pale block of the slot's upper sandstone,
  lighter than the orange wall it drops past, lit by the canyon's light at the height it has reached (the bake's light
  of the walls round the column it falls through, eight bands from the floor to where it lets go) and by the sun where
  the sun reaches it. Its faces are shaded for where each looks as it tumbles, the top lit from the crack overhead and
  the underside in its own shade, and a few chips of grit string out above it as it drops. Before, the stone took the
  floor's light under it and drew as a dark brown shape against the wall. The shadow that swells on the sand before it
  falls is as it was; a stone that lands still bursts into dust and thuds through the pad, and the camera never
  shakes. The game's program tables gain the stone's two states (Tint accepts all 43 WebGPU programs).
- **Tests**: this release's Erosion checks on GL and WebGPU: the flash sweep of the lap and the falls (their strobe
  controls caught), the steady camera (its shake controls caught), the grounding check (its control caught), the
  newcomer's lap with no falls, every course's features (tests/erosion-fun.mjs, each control caught), the program
  survey (nothing missing; no missing state during a rockfall either), prompts, the keys guard (its control caught),
  cart art, cart smoke, sound and colour (their controls caught).

## 0.78.1

- **Every game** moves to cartwheel-engine 0.105.0 (three.c 0.187.43; was 0.102.4 with three.c 0.187.40). After a depth
  prepass the scene pass no longer writes depth for the meshes the prepass drew, so alpha-tested leaf and grass cards
  are depth tested before they shade; the engine also gathers SSAO in its composite on WebGPU, bloom no longer
  multiplies by the exposure a second time, scatter layers can choose which LODs cast shadows, and the web player keeps
  at most three frames in flight. Every game's frame 1200, GL and WebGPU, is the same to the bit as on 0.78.0 (0.77.16
  for the games 0.78.0 left alone). The program tables were generated again and are unchanged; Tint accepts every
  WebGPU program. **Ember Throne** gains the most: GPU time a frame at 1920x1080 High (p95) on the slower test GPU, the
  glowcap wood 28.8 to 21.3 ms on WebGPU and 34.6 to 25.3 on GL; on the faster test GPU 8.28 to 6.46 on WebGPU.
- **Tests**: this release's checks: every game's cart smoke, art, version, prompts and the keys guard (its control
  caught); the program survey of every cart on GL and WebGPU finds no missing state (Destructo's and Detexto's
  player-style runs still outrun their loading screens on the survey host, as before); the depth-fighting scan of
  Towers, Ember Throne, Skate and Pinball finds no pairs (controls caught); Ember Throne's journey on GL and WebGPU.

## 0.78.0

- **Erosion**'s courses are much more to play than a roll along a level floor. Each lays its own ground in the canyon's
  sand (`tools/erosion/course-ground.mjs`, built into the courses by `build-course.mjs` in its copy of the canyon's
  code), and the walls, the floods' wear, the bounce light and the stones all meet it:
  - ups and downs: the floor rises over sand bars and terraces up to two metres and dips into hollows, the tightest
    bends are banked against their outer walls, and the steepest climbs need a run at them (the stick alone cannot
    push the ball up much past 35 degrees);
  - jumps: kickers, a ramp up to a lip the ball leaves the ground from and a slip face it lands on beyond. The flight
    is the ball's own: it leaves the ground wherever the ground falls away faster than it would fall, and a landing
    keeps its speed along the ground and loses what goes into it, with a thud through the pad, never the camera;
  - pitfalls: sinkholes and trenches, each with a clear way past in view from the approach (the side with room, a
    ledge along one wall) and, for a trench, a kicker that clears it. A ball that falls in goes back to the last
    checkpoint: the picture dims over a third of a second and comes back there over half a second, the clock running
    on;
  - hazards: rockfall (a stone's shadow swells darker on the sand for a second where the ball is heading, then the
    stone falls; it knocks the ball aside and bursts into dust) and quicksand (dark, rippled, wet sand that holds the
    ball to a crawl);
  - speed-ups: chutes, channels the floods polished down a descent, which hold the ball to their middle and take it
    faster than the stick can.
  Ember Slot has each of these once, wide and plain; Copper Narrows more of each, a climb that needs a run at it and a
  trench with a ledge or a jump; Saltlight Gorge the most, with narrow ledges, rockfall in a run and quicksand in a
  pair. The floor is kept level and clear within five metres of where each beam of sun lands, and is not raised where
  the crack opens overhead (the sand came up into the sun there and blew out to white). Steering the ball now turns it
  without slowing it, a ball pressed to a wall rolls along it, and the view comes round after the ball from side-on.
  GPU time a frame at 1920x1080 on the bot's lap of Ember Slot (p95) is no worse, a little better with fewer stones on
  the sand: on the slower test GPU 22.0 to 20.0 ms on WebGPU and 21.0 to 19.2 on GL, on the faster 5.9 to 5.4 and 5.5
  to 5.1.
- The courses' ground changed, so **Erosion**'s best times start over (its save data is reset; the settings are
  kept).
- `tests/erosion-fun.mjs` measures every feature of every course in the game's own physics on GL and WebGPU, each with
  a control that must fail: the elevation along the safe line (his level canyon fails it), the air time off each
  kicker (a crawl gets none), each pitfall passed on the safe line by the bot and fallen into by a ball driven at it
  (and taken back to the checkpoint), each rockfall's shadow at least 1.5 s before the stone strikes (cut to nothing,
  it fails), the quicksand's hold (plain sand fails), each chute over 7 m/s (the stick alone on the level fails), and
  every mark on the sand within 3 cm of the ground (laid 8 cm higher, caught). The newcomer's lap of Ember Slot
  finishes without a fall, steering only round what the screen shows; the flash sweep has a stretch of falls
  (`erosion-falls`); the launcher art shows the new features.

## 0.77.16

- **Erosion** runs faster: its exposure meter reads its 32 x 18 points of the frame in parallel, one fragment each into a
  small target, and then sums them, where one fragment used to read all of them in turn. The meter pass takes 0.07 ms
  instead of 0.14 on the faster test GPU and 0.12 instead of 0.18 on the slower. Frames before and after match to
  within one level of 255, GL and WebGPU. GPU time a frame at 1920x1080 (p95) on the slower test GPU: WebGPU 22.02 to
  21.88 ms (GL the same within the noise); on the faster: GL 5.49 to 5.43, WebGPU 5.89 to 5.81.
- **Tests**: Erosion's checks for this release: cart smoke, art, prompts and the keys guard; the program survey of its
  release cart on GL and WebGPU finds no missing state; the flash sweep (strobe control failing), the steady-camera
  check (both shake controls failing), the grounding check (control failing), the newcomer and bot laps on GL and
  WebGPU, the sound check and the colour check (control failing) pass.

## 0.77.15

- **Every game** moves to cartwheel-engine 0.102.4 (three.c 0.187.40; was 0.100.0 with three.c 0.187.37). The engine
  now applies a game's metered exposure on the GPU inside bloom and the tone map, captures reflection probes made once
  under the loading screen, no longer freezes a held shadow map before its casters exist, draws only the moved meshes
  in WebGPU's velocity pass, keeps WebGPU's geometry buffers within the device's limit, and stops writing the
  screen-space G-buffer once nothing reads it. Every program table was generated again for it and came out the same
  (Beat Sync 1534 states, Ember Throne 827, Destructo and Detexto 203 each, Skate 128, Erosion 28, Towers 26 and its
  map view 11, Pinball 22); Tint accepts every WebGPU program.
- **Erosion**: its exposure (the metered EV, the white balance and the highlight roll-off) is applied by the engine's
  bloom and tone map instead of a full-screen pass of its own (`cw_pipeline_set_scene_exposure_texture`), one pass
  fewer a frame. Frames before and after match to within one level of 255, GL and WebGPU. GPU time a frame at
  1920x1080 (p95) on the slower test GPU: GL 21.38 to 20.87 ms, WebGPU 22.26 to 22.02.
- **Tests**: the romdev sessions of the games' tests are named for the game. Checks run for this engine move: every
  game builds as release carts and passes its cart smoke, art, version and prompt checks and the keys guard; the
  program survey of every release cart on GL and WebGPU through romdev finds no missing state (Destructo's and
  Detexto's runs as a player's host loads them end before the loading bar does, as before, and survey nothing); each
  game's frame 1200 against 0.77.12's release cart, GL and WebGPU, matches to within one level of 255; Erosion's
  colour check passes on GL and WebGPU with its control failing, as do its flash sweep (strobe control failing), its
  steady-camera check (both shake controls failing), its grounding check (control failing), its newcomer and bot laps
  on GL and WebGPU and its sound check.

## 0.77.14

- **Ember Throne**: the tree tiles near where a game starts no longer draw their middle and far crowns over the full
  crowns until the player first walks away. A tile now starts with no level set, so its first look at the camera
  shows one crown level only. Before, the levels' identical leaf cards fought for the depth test there
  (`tests/coplanar.mjs` finds none now).

## 0.77.13

- **Ember Throne** runs faster in its leafiest places: its far bushes and its trees keep fewer of their hidden inner
  leaf cards. A bush past 40 m is now its outer 15% of cards (the outer 8% past 80 m), and a tree draws its whole crown
  only within 40 m, its outer half from there to 70 m (swaying still) and its outer quarter beyond
  (`tools/make-foliage-lods.mjs`, world.c `FLORA_MID`). Frames before and after at the same moment differ in under
  0.8% of pixels, all on far bushes and far crowns. GPU time a frame at 1920x1080 High (p95) on the slower test GPU:
  the glowcap wood 30.3 to 28.7 ms on WebGPU and 36.9 to 34.7 on GL, the spire's downs 24.8 to 23.5 and 30.1 to
  28.0, the green hollow 22.3 to 21.3 and 25.7 to 24.3.

## 0.77.12

- **Erosion** runs faster: its stones (7818 of them, 238 thousand small triangles) are left out of the depth
  prepass, which now draws only the walls, the sand and the ball. The stones hide next to nothing, so drawing them
  twice cost more than the shading the prepass saved on them; they are still drawn, and hidden where the walls hide
  them, in the scene pass. Frames before and after are the same to the bit, GL and WebGPU. GPU time a frame at
  1920x1080 (p95) fell by about 0.3 ms on the slower test GPU.

## 0.77.11

- **Ember Throne** runs faster where it draws the most leaves. Its bushes are 450 leaf cards each, and its trees'
  far crowns were the full crowns (960 cards on an oak): from afar every card was still tested and thrown away pixel
  by pixel behind the outer ones. The bushes now have far levels made of their outer cards (the outer half past 40 m,
  the outer 30% past 80 m; the full bush still casts within the sun's 40 m of shadow, and each bush swaps at its own
  distance in one frame), and every tree's far crown is its outer 40% of cards (`tools/make-foliage-lods.mjs`).
  Frames before and after at the same moment differ in under 0.6% of pixels wherever the camera stands where it stood
  (elsewhere the camera's new ease, below, moves it a little). GPU time a frame at 1920x1080 High (p95) on the slower
  test GPU: the glowcap wood 34.7 to 30.7 ms on WebGPU and 41.8 to 36.6 on GL, the spire's downs 27.4 to 25.1 and 33.5
  to 30.3, the hollow 25.4 to 23.7 on WebGPU.
- **Ember Throne**'s camera no longer judders. Walking a slope it followed the body's height in 2 cm steps every
  other frame, and locked on it followed each tick's fit of the hero and the foe, which steps unevenly: both moved
  the picture back and forth at 30 Hz by about a centimetre. The height it orbits and the lock-on framing now follow
  through a short ease (60 and 80 ms; a new foe, a fall or a jump is taken at once). `tests/emberthrone-steady.mjs`
  reads the camera's place every frame of the bot's journey on GL and WebGPU and fails on a shake (four whole swings
  back and forth past 2 mm at 6 Hz or more), with an 8 Hz and a 12 Hz shake laid over the run as the controls that
  must fail, and the camera of 0.77.1 (ADV_PROBE_CAMRAW) fails it.

## 0.77.10

- **Erosion** runs faster: the rock's and the stones' grain noise (simplex noise with its slope, three fields a
  pixel close up) read each lattice corner's gradient from a table of random ones made once (128 cells a side,
  repeating, 8 MB) instead of hashing every corner at every pixel. The grain is a different random set of the same
  size and strength (close-up rock's fine detail before and after agrees within half a percent). GPU time a frame at
  1920x1080 (p95) fell by about 0.6 to 0.7 ms on the slower test GPU.

## 0.77.9

- **Erosion** runs faster: the sand's clumps of grains (the same Perlin noise at 3 mm and 9 mm) are read from a
  texture of that noise made once (256 cells across, repeating, 4 texels a cell, 4 MB) instead of worked out at every
  pixel near the camera, where they took 48 hashes a pixel. The clumps are a different random set of the same size and
  contrast (the sand's mean colour and its fine detail near the camera agree within 3%). GPU time a frame at 1920x1080
  (p95) fell by about 0.6 to 0.9 ms on the slower test GPU and about 0.6 ms on the Steam Machine GL.

## 0.77.8

- **Erosion** runs faster: the rock's mud runs (a Perlin noise field) read each lattice point's gradient from a table
  the course load fills, the same hash worked out once for every lattice point the walls reach (a volume of about
  3 MB), instead of eight hashes at every pixel. Frames before and after are the same to the bit (a control with the
  table emptied changes them). GPU time a frame at 1920x1080 (p95) fell by about 0.3 ms on the slower test GPU, GL and
  WebGPU.

## 0.77.7

- **Erosion** runs faster: the rock's noise volume (64 texels a side, half floats) is a 3D texture read with one
  filtered fetch a field, where its atlas of slices took two fetches and the blend between them, five times a pixel.
  Frames before and after are the same to within one level in 255, GL and WebGPU. GPU time a frame at 1920x1080
  (p95) fell by about 0.3 ms on the slower test GPU on WebGPU and about 0.1 ms on GL.

## 0.77.6

- **Erosion** runs faster: each sand grain's glint reads its place in its cell and the lean of its facet from a
  texture of random bytes made once (1024 by 1024, 4 MB) instead of hashing them at every pixel, and the facet's glint
  is worked out from the bump and the lean without building the facet. The grains that glint are a different random
  set, as many and as bright (the sparkles in a frame counted before and after agree within half a percent). GPU time
  a frame at 1920x1080 (p95) fell by about 0.2 ms on the slower test GPU on GL and about 0.1 ms on the Steam Machine
  GL.

## 0.77.5

- **Erosion** runs faster: the sand's hummocks (two noise fields of where a point lies on the sand, .03 m and .008 m
  high) are worked out once a course while it loads, as their slope over the sand, into a second texture beside the
  sand's noise (32 texels a metre, about 23 MB), and each pixel turns the slope it reads into the shading it gave
  before, instead of working out the two noise fields at every pixel of every frame. Frames before and after are the
  same to within one level in 255. GPU time a frame at 1920x1080 (p95) fell by about 0.7 ms on the slower test GPU,
  GL and WebGPU.

## 0.77.4

- **Erosion** runs faster: its camera response (the vignette and the film curve) is worked out by the engine's tone
  map pass as a scene grade instead of in a full-frame pass of its own, and bloom's composite goes into that pass too:
  two full-frame passes fewer, the picture the same to the bit.

## 0.77.3

- **Erosion** runs faster: four of the sand's noise fields (the wind's warp of the ripples, the ripples' patches, the
  sand's tint and where it is trodden), each a metre or more a feature, are worked out once a course while it loads,
  at the height of the sand's own triangles, into a texture of 32 texels a metre over the sand (about 23 MB), and read
  in one filtered fetch instead of four noise evaluations a pixel. Frames before and after are the same to within one
  level in 255. The sand's pass costs about 1.8 ms less on the slower test GPU.

## 0.77.2

- **Erosion** runs faster: the steel ball's reflection is baked. The canyon never moves, so what the ball reflects at
  a place along the course is the same every time it rolls by. It was captured round the ball every frame (six
  renders of the canyon and the reflection's whole prefilter, the largest cost of the frame after the scene itself);
  now it is captured once a course, at a point every 2 m along the line at the ball's height, with the ball's own
  shade and shadow on the sand under it as a frame of play has them, while the course loads (about 80 frames, under
  a page that continues the loading screen). The ball reflects the two captures either side of it, cross-faded by how
  far it has come from one to the next. Frames side by side with the old reflection match except for the groove the
  ball leaves, which its reflection no longer shows. The sand's glints work out only the grains whose glint can fall
  in a pixel (the same picture, less work). A course chosen from the list loads on a page of its own. GPU time a frame
  at 1920x1080 (p95) fell by about a quarter on the test GPUs, GL and WebGPU.

## 0.77.1

- **Erosion** is the colour of sandstone again on a player's screen. 0.76.1 drew its canyon black and white there (the
  rock black with white streaks, the sand blown to white): the sun's shadow map, drawn once a course and then held,
  was being drawn while the loading screen compiled the scene's shaders a few objects at a time, so the map held was
  a map of a few objects. It is now drawn after the loading screen, and not held until it has been drawn whole (so a
  course chosen from the list gets its own map too). The tests had missed it because they load the cart
  deterministically, which does the warm-up inside one frame. `tests/erosion-colour.mjs` loads the game cart as a
  player's host does, on GL and on WebGPU, and checks the title's frames are the canyon's colour (at most 15% of each
  frame clipped or grey, its mean warmth at least 45), with each frame turned black and white as the control that must
  fail (0.76.1's release cart fails it, 0.76.0's passes); `tests/erosion-compare.mjs` checks both builds' colour too.
  The sound of 0.76.1 is kept.

## 0.77.0

- **Every game** moves to cartwheel-engine 0.100.0 (three.c 0.187.37; was 0.93.0 with three.c 0.187.26). The engine's
  G-buffer is now written by the scene pass, and every opaque material writes it, so the screen-space reflections no
  longer depend on draw order; WebGPU keeps asset textures off the heap once uploaded; foliage with smoothed alpha
  edges under the sun's cascades fits WebGPU's four bind groups; props can follow the terrain as its coarser levels
  draw it. Every program table is generated again for the new shaders (Beat Sync 1534 states with its G-buffer
  states, Ember Throne 827, Destructo and Detexto 203 each, Skate 128, Erosion 28, Towers 26 and its map view 11,
  Pinball 22); Tint accepts every WebGPU program. Reflection probes keep the GGX filter (0.100.0's cheaper filters are
  opt in), and the tables need nothing new for 0.100.0.
- **Ember Throne**: the trees stand on the land as it is drawn. Past the finest terrain level's reach the coarser
  levels draw a slope a little off the height the trees were planted on, so a tree on a far hillside could float;
  every tree now follows the drawn surface (the engine's `cw_terrain_follow`). The grounding check walks the meadow
  for 600 frames and finds every shown tree's foot on the drawn land (536 checked); with the trees left on the height
  lookup (`ADV_PROBE_TREES_NOFOLLOW=1`) the same walk finds 8 floating, as it must.
- **Ember Throne**: the meadow's foliage cards (the path grasses and wisps, flowers, bushes, ferns, field grass and
  reeds) have smoothed alpha edges like the grass, which the engine can now draw on WebGPU. Timed at 1920x1080 on an
  RX 7600 class GPU against the same cart with them off, the difference is within the noise on GL.
- **Ember Throne** on WebGPU needs 507 MB of wasm memory with the whole world built (1224 MB before; GL 496 MB, was 495).
- **Tests**: checks run for this engine move. Every game builds as release carts and passes its cart smoke, art,
  version and prompt checks and the keys guard; the program survey of every release cart on GL and WebGPU through
  romdev (28 runs a game, with preset switches) finds no missing state (surveyed on 0.99.2, whose draws 0.100.0
  keeps; the build's table check passes every table on 0.100.0). Destructo's and Detexto's runs as a player's
  host loads them end before the loading bar does, as before, and survey nothing. The whole flash sweep passes on GL
  and WebGPU (15 entries, every control failing), Beat Sync's style check passes on GL and WebGPU (every style drawn,
  readable notes, controls failing), and the grounding checks of Ember Throne, Erosion and Lanternfall pass with their
  controls failing.

## 0.76.1

- **Erosion** runs faster. The sun's shadow map holds the canyon alone and is drawn once a course, then held: the
  canyon never moves, and it was being drawn again every frame over two million triangles. The ball's shadow is now
  worked out exactly by the rock, the sand, the stones and the lines across the slot (a ray to the sun past the
  ball, its edge softened by the sun's width), so it sits where it did, sharper at the ball's foot. The ball's
  reflection draws the canyon in copies of its materials that leave out what a reflection seen that small could
  never show (grain, pits, knots, footprints, the sand's glints), and the frame starts with a depth-only pass, so the
  sandstone and the sand are worked out once a pixel. Frames before and after match except at the ball's shadow. GPU
  time a frame at 1920x1080 on the test GPUs fell by 15 to 25% (p95, GL and WebGPU), and the long frames over 20 ms
  are rarer. `tests/erosion-perf.mjs` times a lap of the bot through romdev with the pipeline's pass timers (GL and
  WebGPU; controls at four times the pixels and against an impossible bound must fail); `tests/erosion-compare.mjs`
  puts the same frames of two builds side by side with their difference.
- **Erosion** sounds like wind in a canyon and a ball on sand, not static. Most of its sound was noise above 4 kHz
  (the sand pouring in every sunbeam, sixteen of them at once, and a fluttering 5 kHz hiss under the ball, loud
  enough to drive the limiter all the time). Now the wind is a low breath and a softer moan down the slot that swell
  with the gusts, with a faint whistle only in the strongest; the sand in the beams is a sparse trickle of single
  grains heard only close by; the ball rolling is the crunch of sand under it and a low rumble, both following its
  speed and silent at rest; the knocks are duller. Everything is still made in code, every loop crossfaded where it
  starts again, the bus darkened over 6 kHz and run under its limiter. `tests/erosion-sound.mjs` records the mix to
  WAV through romdev (rolling, and at rest on the start line) and checks the energy over 4 kHz, the spectral centroid,
  clipping, clicks and dropouts, with white noise at the same level and a recording with dropouts cut in as controls
  that must fail.

## 0.76.0

- **Erosion** (was Narrowline): the game takes the name of the work it is a port of, Mr.doob's Erosion (Codevember
  2026, MIT), extended into a game. Its name, description, README and credits all say so. The cart and its apps are
  `erosion` and `erosion_auto` (`org.cartwheel.erosion`), the title reads EROSION, and its directory, tests, program
  table, debug switches (`EROSION_*`) and every CI and release list follow. The launcher logo, title, cover and
  screenshots are made again from the game's own frames with the new name. The three courses keep their names.
- **Erosion**: the pools of sun on the sand no longer clip to white. At the exposure the canyon is metered to, a pool
  where the sun reaches the sand is many times white; it clipped and bloomed, and with the camera rolling past them at
  the finish of Ember Slot the lower screen swung between sand and white three times in one second, the flash limit.
  The exposure pass now rolls off what is far past white (from 1.5 towards 4 times white, by the brightest channel, so
  the colour holds), after the metering, so the exposure and everything under the knee are as his. The flash sweep's
  lap of Ember Slot now peaks at 2 flashes in a second (was 3), on GL and WebGPU; with the roll-off switched off
  (`EROSION_HIGHLIGHT=0`) the same lap still gives 3.

## 0.75.1

- **Narrowline**: its launcher description opens by naming what it is, a port of Mr.doob's Erosion (Codevember 2026,
  MIT) grown into a game, so the credit shows wherever the cart is listed.

## 0.75.0

- **Narrowline**: a new game. A polished steel ball rolled against the clock round slot canyons for one player: from
  the start line through the checkpoints all the way round a loop of sandstone canyon to the start line again, on three
  courses (Ember Slot, Copper Narrows and Saltlight Gorge), the best time on each kept. The left stick or the d-pad
  rolls the ball the way the camera looks, the right stick or the shoulders turn the view; brake, back to the last
  checkpoint and back to the start line are on the pad, and a knock off the rock rumbles the pad, never the camera.
  Each checkpoint's number and the finish card swell in and fade, never flash.
- **Narrowline**: the canyons are grown by a port of mrdoob's "Erosion" (Codevember 2026 / 19, MIT; the game's CREDITS
  has the licence): his canyon, floods, bounce light, sandstone, sand, stones, steel, sky, metering, exposure,
  vignette and tone map, sand streams, the ball's groove and dust, his sound and his walk under the title, each course
  from a seed of its own. The canyon assets are made by the game's tools at build time and kept in the repository.
- **Narrowline**: every stone sits in the sand. The stones are laid on the canyon's analytic floor, and the sand the
  player sees lies a centimetre or two under it here and there, so 60 to 116 small stones in each course stood clear
  of it; each is now lowered into the sand under it (tools/erosion/seat-stones.mjs, run by the packing). A new check
  (tests/narrowline-grounding.mjs, in CI) finds every stone in the open touching the ground or a wall, with a control
  (every stone raised 3 cm) that must fail.
- **Narrowline**: the laminae's table is in half floats, so the canyon draws on every WebGPU device (a float texture
  cannot be filtered on a device without float32-filterable).
- **Tests**: Narrowline is in every list the release uses: CI's games, its self-playing cart, the prompt check, the
  keys guard, the cart smoke, the launcher art and version checks, and the flash sweep (a lap to the finish card on GL
  and WebGPU, with the strobe control). Its own checks run through romdev on GL and WebGPU: a newcomer's lap on the pad
  alone to the finish card, the bot's lap, the camera held steady over a lap (with two shaken controls that must
  fail), the look and port frames, and the first frames' GPU errors.

## 0.74.1

- **Tests**: the cart smoke runs Ember Throne's cart 260 frames (was 150): with 815 programs its shader warm-up under the
  loading bar outlasted 150 frames on a slow CI runner, so the shot caught the loading screen and the 0.74.0 release did not
  publish. 0.74.0's game changes ship in this release.

## 0.74.0

- **Ember Throne**: the cliffs are rock. Every face of the land steeper than 33 degrees, in every region, is heaped with
  the kit's painted rocks (over 7,000 of them): each its own size, stretch and turn, leaned out along the face and
  overlapping the next, so a wall reads as broken stone in ledges and overhangs instead of one flat painted plane. The
  canyon and the keep take the kit's desert stone, the other regions its grey, each tinted to its region and varied rock
  by rock; grass, ferns and bushes grow on the flatter rock tops, and talus lies along the foot of the faces everywhere.
  The rocks are drawn only: the land's own collider is still the wall.
- **Ember Throne**: the rocks are seated against the land as it is drawn, not the height lookup. The terrain draws far
  ground on a coarser grid, so a far face stands metres from its true place; each rock's base is put under the land as
  every terrain level that can draw it at the distance it shows draws it (a rock that would sink too deep for that shows
  only nearer). The grounding check tests every rock against those levels and every ledge plant on its rock, with a new
  control (the far rocks seated by the height lookup alone) that must fail.
- **Ember Throne**: the flanks between the cliffs keep their region's ground (the canyon's sand, the underway's earth),
  and what shows of a face between the rocks is a darker, finer stone.
- **Ember Throne**: the houses are the village kit's buildings: brick walls with a timber beam along the top, plaster
  inside, windows here and there, round-tiled roofs and gables, fitted to the old wall boxes (the walls collide exactly as
  before). The spire's tower is built of the same walls, ten storeys with a beam at each and a flagstone top.
- **Ember Throne**: the raiders carry the kit's bronze axe, and the maul has a forged eight-sided head with chamfered
  faces, bronze bands and a socket, in place of flat boxes.
- **Ember Throne**: the marsh's sand path no longer shows white dots (the paths' painted pebbles, lit from one side, read
  as holes); the pebbles are the kit's, darker than the path. Reeds grow along the marsh's water line, and the marsh, the
  spire's downs and the glowcap wood get the hollow's foliage on their dry ground.
- **Ember Throne**: the glowcaps are the kit's mushroom grown to tree size, its painted violet cap glowing softly.
- **Ember Throne**: program table regenerated; launcher art recaptured.

## 0.73.0

- **Ember Throne**: every region's trees are the kit's painted trees now (the canyon's gold aspens, the marsh's teal
  willows, the keep's and the heights' pines and frosted firs, the downs' and the wood's oaks); only the wood's glowing
  mushrooms stay the game's own.
- **Ember Throne**: the canyon floor is no longer an empty plane: tall grass, wisps and bushes grow on its sand in drifts and
  along its paths, the kit's rocks lie at the foot of its walls, and the boulders are a lighter, warmer stone.
- **Ember Throne**: the far mountains are five rings of rounded ridges, each fading down into the haze at its foot, the
  farthest palest, and the height fog is a light sky blue (the sky's own horizon colour washed the far hills white).
- **Ember Throne**: softer light. The sun stands at mid-morning (shorter shadows), its cascades are 1024 (a little soft
  where 2048 drew razor edges from the closer camera), and the hollow's blue fill is stronger, so shade reads coloured.
- **Ember Throne**: the blade's ribbon is a soft warm arc that fades a third of the way back, not a bright wedge; the
  keep's paving is smaller, warm grey-brown stones beside the red brick.
- **Ember Throne**: the launcher art is recaptured.

## 0.72.1

- **Ember Throne**: the sacks (the kit's bag) stand on a flat base again: its rounded bottom touched the floor along a
  strip a quarter of a metre wide, and tests/emberthrone-props.mjs wants a real stance; the bottom eight centimetres are
  pressed flat.
- **Tests**: the depth-fighting scan of Ember Throne's world leaves out the meadow's eight foliage layers (kit plants the
  engine scatters at random places and turns, which cannot share a plane; their card faces took the scan past CI's
  limit), and draws the run cheaply (no sun shadow, the terrain at its lowest shading, no bloom or TAA) for 40 frames:
  the scan reads geometry only and sees the same 261 meshes as at 120 frames. Every mesh the game builds or places is
  still scanned.

## 0.72.0

- **Ember Throne**: one stylized look, the hollow first. The world now matches its hand-painted characters instead of
  setting photo scans beside them. The trees, boulders, cliff rocks, foliage, the buildings' materials and the
  villages' barrels, crates, sacks and cart come from the CC0 Quaternius kits (Stylized Nature, Medieval Village and
  Fantasy Props MegaKits; see CREDITS), converted by tools/make-stylized.mjs. The props and boulders fill the boxes of the
  ones they replace, so every body and the grounding are unchanged. The photo-scan tools (make-masonry.mjs,
  make-rocks.sh) are gone.
- **Ember Throne**: the ground is painted. tools/make-ground.mjs paints the eight terrain layers in the kit's style:
  grass in broad patches with brush strokes, earth paths with a few pebbles, rippled sand, rock in big lit facets, moss,
  rounded paving stones, snow and ash, all at one saturation and each checked to tile.
- **Ember Throne**: the hollow's big shapes. Its slopes keep their grass up to 45 degrees over painted stone faces, with
  the kit's rocks heaped at the foot of every face (drawn only); three rings of painted mountains stand round the world,
  the farthest palest; tall grass, wisps and flowers line the paths' edges and bushes, ferns, flowers and clumps of
  grass grow in drifts across the sward (scatter layers on two density maps the game writes, nothing on a path, a stair,
  a building or the bot's way); the oaks and birches are the kit's painted trees. The terrain's finest level reaches
  48 m and its full shading 220 m, so near faces keep their shape and the hills stay painted instead of a flat colour.
- **Ember Throne**: the hollow's light. A warm key sun with a cool blue fill (shade reads blue, not grey), a lighter haze
  that leaves the hills their shapes, a deeper blue sky with a painted cloud layer, and the figures' rim of light on at
  the play camera's distance.
- **Ember Throne**: a closer camera. The play camera stands 4 m back looking at the shoulders (it was 5.6 m back at the
  head), so the hero fills about two fifths of the frame. The camera is simulation, but only its distance and pitch
  moved: the yaw the stick is read against is the same, so every gate's recorded state (positions, the rules' hash) holds
  unchanged, on GL and WebGPU. The lock-on framing is unchanged.
- **Ember Throne**: the program table (756 states) and the launcher art are regenerated. The grounding check also covers
  the cliff rocks, with a second control (a rock lifted clear of the ground) that must fail.

## 0.71.1

- **Tests**: the cart smoke test runs Ember Throne's cart 150 frames (as beatsync's). With its program table at 696
  states its shader warm-up under the loading bar outlasts 60 frames on lavapipe, so the shot was of the loading bar
  (40 colours) and the check failed although the cart runs; at 150 frames the shot is of the game (about 310,000
  colours).

## 0.71.0

- **Ember Throne**: real rocks. The boulders and every scattered stone are a photo-scanned weathered boulder, and the
  canyon's, heights' and wood's standing rocks a scanned block of rock stood up as a column, both CC0 from Poly Haven
  (see CREDITS), with their colour and normal maps; the white faceted boxes are gone. tools/make-rocks.sh fetches and
  converts them (headless Blender, the props' converter). Each fills the footprint the old one did, so the bodies,
  the stones' fit (tests/emberthrone-stones.mjs) and the grounding check pass as before. The launcher art is
  recaptured.

## 0.70.0

- **Ember Throne**: the world's light and stone, the first part of a new look. Shade keeps its detail: the sky's fill
  under the sun is more than four times as strong as before, so a wall's shaded face, a hillside away from the sun
  and the ground under a tree read as lit stone and earth instead of black, and contact shade comes from ambient
  occlusion (GTAO from the depth, half resolution) at the feet of figures, walls and props. Distance reads through
  height fog in the sky's own horizon colour, thicker in the low ground and thinning with height, with a lobe toward the
  sun; the sky itself stays clear.
- **Ember Throne**: real masonry. The buildings' six materials are CC0 photo-scanned sets from Poly Haven (weathered
  rubble courses for the hollow's ruins and stairs, dusky dressed sandstone for the keep, pale ashlar for the
  Tidecaller's temple, flagstones, old planks and roof slates; see CREDITS), graded to each place's palette, at a
  consistent real size (stones of 20 to 40 cm, slates of 10 cm, planks of 20 cm). The flat red brick keep is gone.
  Every block of a wall is a little lighter or darker, warmer or cooler than the next, and every face goes darker and
  damper toward the ground it stands on. Walls carry trim: a base course at the foot, a flagstone coping along the top,
  quoins at the ends, piers along the long walls rising over them, and merlons along the keep's tall walls (all drawn
  only: collision, walkable ground and paths are as before).
- **Ember Throne**: the ground. The paving is a mossy cobble with the moss in its joints at about 15 cm a stone (the
  keep's square blotches of moss are gone; packed dirt now works into the joints over wide stretches instead), and the
  canyon floor is gravelly sand in place of the cracked-tile sandstone.
- **Ember Throne**: the braziers burn with a flame of their own: tongues of fire from a flipbook (each born at the bowl,
  swelling, letting go and thinning away upward), several at once and evenly staggered, so the fire holds one
  brightness with no flicker (the flash sweep passes on GL and WebGPU). The old cone-shaped tongues are hidden.
- **Ember Throne**: the cart's memory ceiling is 2 GiB. On WebGPU hosts the cart's heap peaks well above a GL host's
  while the world's textures upload (about 1 GB against 0.45 GB at 4K), which left no headroom under 1 GiB.
- **Ember Throne**: the launcher art is recaptured from the new world.

## 0.69.1

- **Destructo and Detexto**: one aim, one flight. Every ammunition now leaves the launcher at the same speed (62 m/s)
  along the aim, so switching between shot, heavy ball and charge never moves the aim path, its reach or where the shot
  lands. Each keeps its own punch by its mass and what it does on arrival: a shot is a 50 kg ball (96 kJ); a heavy ball
  is 135 kg (the momentum it had before), its burst crushing with the 168 kJ it had over a wider reach and driving what
  is behind it harder, then going on through with more left than a shot; a charge is a small bomb that goes off where
  it first touches anything (260 kJ, as before). The aim path's beads glow in the loaded ammunition's tint (a shot the warm white it had,
  a heavy ball a cool steel, a charge an ember); nothing else about the path changes. There is no lob any more: the
  bot and the human-like player blow a housed crystal's wall open with a charge (a heavy ball when there is none).
- **Destructo and Detexto**: every crystal is inside its landmark. A crystal used to sit on a roof or on the ground
  beside the building, where a shot could reach it in the open (66 of 83 crystals could be hit by a straight shot from
  somewhere round the launcher's circle). Each now lies in a pocket inside the landmark near where it stood: a hollow
  in it (a tower's shaft, on the ground or on a floor laid across it), or cells carved out of its mass, with the
  landmark all round it; the crystal is laid before the bricks, so the bricks over a carved pocket stand on it.
  Stonehenge's two crystals are sealed in the legs of the two side trilithons at the back. The pockets are baked
  (src/house_baked.h) so a level builds as fast as before. Level changes: Iron Lady has one crystal (its lattice has
  room for one housed crystal), Stonehenge gives two charges and its par is 4.
- **Tests**: `tests/destructo-levels.mjs` adds the housed check: from none of 64 places round the circle does a
  straight shot reach a crystal before it meets the landmark (control: the crystals on top of level 1 as before, which
  must fail). `tests/destructo-ammo-path.mjs`: the launcher aimed once, each ammunition fired with that aim: the aim
  path lands in one place for all three and the shots strike in one place (control: the old speeds, 62, 40 and 28 m/s,
  must put them apart). `tests/destructo-ammo-look.mjs` captures the aim path with each ammunition for review.

## 0.69.0

- **Ember Throne**: the barrels, crates, grain sacks, braziers and pillars are new models. Each was generated by an
  image-to-3D model (TRELLIS.2 for the barrel, the sacks and the pillar; Step1X-3D for the crate and the brazier) from a
  reference picture made with Stable Diffusion XL, and converted for the game by a new script,
  games/emberthrone/tools/make-ai-props.sh (headless Blender: games/emberthrone/tools/ai-props/convert_ai_props.py). It
  decimates each one to 3,000 to 7,000 triangles (the sacks are remeshed and their colour baked onto the new surface),
  sizes it to the prop it replaces, puts its base on the ground and scales its texture to 512 (the small props) or 1024
  (the brazier and the pillar). The barrel now lies on a cradle; the pillar's shaft is stretched between its base and
  capital to the old height. The brazier's own baked flame is cut away: its flame is still the game's glowing tongues,
  now standing in a pierced iron bowl whose holes and ember bed glow (an emissive map made from its colour). CREDITS
  lists each model and licence; the sources' checksums are in tools/ai-props/sources.txt.
- **Ember Throne**: the blocking boxes of the barrels, crates and sacks follow the new footprints (a barrel 0.4 m from
  its middle, a crate 0.38, the sacks 0.42; each as tall as its model), a brazier blocks 0.5 m round, and the props of a
  pile stand 1.05 m apart (0.8 before) so two lying barrels never cross. The program table is generated again for the
  new materials.
- **Tests**: tests/emberthrone-props.mjs (in CI) holds each new prop to its place: its lowest point on the ground, a
  real stance under it, a footprint that matches its blocking box and its triangle budget, with two controls that must
  fail (a barrel lifted 5 cm, a crate stood on one corner). games/emberthrone/tools/capture-props.mjs frames every
  place the props stand, from a player's height, through romdev on GL and WebGPU.
- **Ember Throne**: the launcher pictures that show the replaced props are taken again from the cart
  (tools/capture-art.sh and tools/make-art.mjs): the background and title (the meadow's barrels and sacks), and the
  marsh, keep and Tidecaller screenshots (the temple pillars, a brazier and the keep's barrels). The cover, icon, logo
  and the meadow and canyon screenshots show none of them and are unchanged.

## 0.68.3

- **Lanternfall**: the rock under an overhang reads as rock in the air of the scene, not a flat cut-out slab. Every
  underside (a ceiling's flat bottom and the sloping face that smooths a stepped overhang) now hangs a chipped,
  undulating edge of the rock's own texture a little below the tiles, the sloping faces bulge slightly instead of
  running ruler straight, and short stalactites hang where the air below has room. The edge is shaded: a thin dark
  rim, a soft band of the scene's haze and bounce light just inside it, and a feather of a pixel or two outward, so
  there is no hard cut against the sky.
- **Lanternfall**: the backdrop under a rock ceiling falls into a cave's shade (a soft gradient on the wall layer,
  over the room's back wall and under the rock), so the far trees and towers recede under the ceiling instead of
  reading as an open forest inside the cave.
- Drawing only: the tiles the bodies collide with, and everything the player stands on or bonks, are unchanged.
- **Lanternfall**: the launcher art and the README picture are drawn again from the carts.

## 0.68.2

- **Every game** reads the controller only and binds no keys. Every wasmcart host maps the keyboard to pad 0 with one
  common keymap, so the games' own keyboard bindings (`key:` in each input map: beatsync, destructo, detexto, Ember
  Throne, jewels, lanternfall, pinball, skate and towers) are gone; every action keeps its pad, stick, trigger, mouse
  and touch bindings, and no action was bound to keys alone. A keyboard player is pad 0 and reads the pad's glyphs.
- **Every game** draws the pad's glyphs for a keyboard player: with no key bindings, a raw key a host passes outside
  its keymap (or the mouse moved over the picture during play) would leave the engine's prompts on a device with
  nothing to draw. Each game now asks `games/common/pad_prompts.h` once a frame, which draws those seats' prompts as
  the pad (jewels keeps the mouse's own look, since the mouse plays there), undoing only its own forcing so a test's
  forced device stands. Jewels' cursor and hint button no longer have a keyboard branch.
- **Docs**: the controls tables (lanternfall, towers, skate) lose their keyboard column, and the READMEs, design notes,
  input map comments and AGENTS.md say the keyboard plays as pad 0; AGENTS.md states the rule.
- **Tests**: `tests/check-no-keys.mjs` (in CI) fails on a `key:` binding in any game's input map and on a key name
  (Space, Enter, Esc, WASD, arrow keys, letters such as "Z / C") in a game's strings; its control,
  `tests/keys-guard-fixture`, must be caught line for line. `tests/emberthrone-one-seat.mjs`: on the cart through
  romdev, Start and play's presses as pad 0 alone seat exactly one player, and a raw key alone leaves P1's prompts on
  the pad (the build before turns them to the keyboard, which fails); its control (the same presses with raw Enter and
  Space alongside pad 0) seats two. beatsync's newcomer gate and pinball's flipper gate play on the pad only (their
  keyboard runs removed). Every game builds (native and cart) and passes its prompt check, cart art, version and smoke.

## 0.68.1

- **Every game** moves to cartwheel-engine 0.93.0 (three.c 0.187.26 as before). The engine's water reflection no
  longer flickers on a steep swell or a calm day: a pixel's read moves toward the reflection's horizon at the full rate
  near the line and eases further out, never reads over the horizon, and the mirror height follows the water where the
  view looks instead of jumping from frame to frame. A water surface with no ripple grid is lit instead of drawn black.
  On GL a texture whose colour space a game sets after the load now draws in that colour space, as on WebGPU. The
  program tables of the four games that draw water (beatsync, destructo, detexto and Ember Throne) are generated again
  for the new water shaders, one at a time; the other tables are unchanged.
- **Every game** draws as before on GL: at the same seed and frame (each game's title at frame 300 and a stretch of
  play), every picture from 0.68.0 and 0.68.1 matches bit for bit on GL: no view checked changes with the GL texture fix.
- **Tests**: checks run for this engine move. Every game builds (native, and release carts) and passes its cart smoke,
  art, version and prompt checks, and its cart has no missing program state on GL or WebGPU through romdev with a
  preset switch in every run. The whole flash sweep passes on GL and WebGPU, every control failing as it must, the water
  games' entries (beatsync-hard, destructo-play, destructo-auto, detexto-collapse, emberthrone-journey) among them.
  Destructo's water gate and Ember Throne's journey gate pass on GL and WebGPU. A cart loaded as a player's host loads
  it (no seed, the warm-up spread under the loading screen) shows its first frame between 120 and 240 frames in
  destructo and detexto, as with 0.68.0, so their survey runs 600 frames.

## 0.68.0

- **Every game** moves to cartwheel-engine 0.92.0 (three.c 0.187.26 as before). The engine's debug channel gains
  `screen`, which says where nodes are on the picture (a 3D node's meshes as a box through its view's camera, a
  control's rectangle, a 2D node's point) in drawable and canvas pixels, per view in split screen, and `screen watch`,
  which boxes up to 16 nodes at the end of every frame into the debug field screen.box, for overlays that follow things
  in a recording. Nothing else in the engine changed, so every program table is unchanged (the build's table check
  passes).
- **Tests**: checks run for this engine move. Every game builds and passes its cart smoke, art, version and prompt
  checks, and its cart has no missing program state on GL or WebGPU through romdev. In Ember Throne the hero (node
  Rig0), running through the raiders' meadow with the sun's shadows off, is boxed by `screen watch` at four points on
  GL and WebGPU: the box holds 94 to 98% of the pixels that hiding the hero changes; a raider's box and the hero's own
  box moved aside hold under 1% of them.

## 0.67.1

- **Detexto** has a new logo in its own ASCII look: the name drawn in Fira Mono characters by the ASCII renderer's cell
  rule (ramp characters inside the letters, line and corner characters along their edges), in the neon hues of the
  game's stone, steel and target blocks, with the pass's glow on a transparent background. It is 2266 x 489, where the
  old one was 1140 x 333, under the art rules' minimum of 1280 wide or 720 tall. The cover and title screen carry it.
  games/detexto/tools/make-logo.mjs makes it; make-art.sh runs it.
- **Tests**: tests/cart-art.mjs (what CI runs) holds every cart to cartwheel-engine's check-art as well as wasmcart's
  art rules. It passed the small logo because wasmcart's rules check a logo's shape and transparency but not its size;
  a new control (a cart with a 1140 x 333 logo) must fail. The beatsync-song and beatsync-menus gates leave
  cw.pass_builds out of the WebGPU-vs-GL state comparison: the engine counts each backend's own work there (pass
  programs on GL; programs and their render pipelines on WebGPU), so the same run reads 36 on GL and 62 on WebGPU. Each
  backend still compares it with its own control, and the WebGPU control still fails against GL.

## 0.67.0

- **Every game** moves to cartwheel-engine 0.91.0 (three.c 0.187.26 as before). At High the engine's water draws the
  meshes that cross its surface (a post, a reed, a hull, a rider's legs) into the refraction at the view's own size, so
  their outline under the line stays sharp instead of stepping. The program tables of the four games that draw water
  (beatsync, destructo, detexto and Ember Throne) are generated again for the new water shaders, one at a time; the
  other tables are unchanged.
- **Ember Throne**: at the marsh temple the posts standing in the water keep their thin outline under the surface
  (0.04 % of the picture changes, all of it there, the same on GL and WebGPU). At the same seed every other frame
  checked is the same as on 0.66.0: bit for bit on WebGPU, and within 1 of 255 on GL (the title sky). Beatsync's sea,
  the Hoover Dam's lake in destructo and detexto and every other scene checked draw bit for bit as before.
- **Tests**: checks run for this engine move. Every game builds (native, and release carts) and passes its cart smoke,
  art, version and prompt checks, and its cart has no missing program state on GL or WebGPU through romdev with a
  preset switch in every run. The flash sweep's entries for the water games (beatsync-hard, destructo-play,
  destructo-auto, detexto-collapse, emberthrone-journey) pass on GL and WebGPU, destructo-auto-control failing as it
  must. Destructo's water gate passes on GL and, now that the engine's gate runner runs tool gates on the WebGPU axis,
  on WebGPU too; Ember Throne's journey gate passes on GL and WebGPU.

## 0.66.0

- **Every game** moves to cartwheel-engine 0.90.0 (three.c 0.187.26). The engine's water gains collars where things
  stand in it, a reflection that meets what stands in the water on a swell, and foam that stands back only where an
  object meets the surface; the refraction stays the half-view planar one at High. The program tables of the four games
  that draw water (beatsync, destructo, detexto and Ember Throne) are generated again for the new water shaders; the
  other tables are unchanged.
- **Ember Throne**: the marsh water changes by a few levels in a band across it (0.05 % of the picture, at most 18 of
  255). At the same seed every other frame checked is the same as on 0.88.0, bit for bit on WebGPU and within 1 of 255
  on GL (Ember Throne's title sky, jewels in two pixels).
- **Tests**: checks run for this engine move. Every game builds (native, and release carts) and passes its cart smoke,
  art, version and prompt checks, and its cart has no missing program state on GL or WebGPU through romdev with a preset
  switch in every run. The flash sweep passes every entry on GL and WebGPU, every control failing as it must. Ember
  Throne's journey gate, the hair and garment check for all five figures, the motion check, the grass walk (flicker
  excess 4.01) and Destructo's water gate pass on GL and WebGPU.

## 0.65.3

- **Ember Throne**: the sword trail now stays on the blade. It used to be placed before the swing's pose was
  updated, so in a fast cut it trailed a tick behind the sword, up to a metre and a half. It is now placed on the
  blade as it is drawn, about 4 cm from the tip on average.
- **Tests**: the blade trail check measures the trail as drawn against the blade as drawn, and fails with the trail
  two frames behind (it used to compare two reads of the same pose and could not fail). The lock-on framing check
  gets a control on the same cart (the framing switched off), and Destructo's loading check runs on a heavier level,
  where its control (the old blocking load) fails as it must.

## 0.65.2

- **Destructo**: the replay eases in instead of cutting. From the result camera the view turns round the structure to
  the launcher's side over a second, keeping the structure in view, while the shot waits. Then it follows the shot
  from just ahead of the muzzle, so the launcher's barrel and wheels no longer sweep through the lower corner. The
  view stays between the shot and the structure, so it does not dip to the shot as it fires. The bot's play now has
  at most two flashes in any second on GL and WebGPU (about nine levels on GL, six on WebGPU; it was three, the
  limit). `dm set CAM_CONTROL 1` still brings back the old cameras and fails the flash sweep.

## 0.65.1

- **Destructo**: the replay no longer flashes. It used to cut to a turn round the structure, then swing across the
  scene to the shot a few frames later and back to the impact, so bright sky and dark rock crossed a sixth of the
  screen four times in a second. It now cuts to the launcher's side and follows the shot from there. The result
  camera turns round the structure instead of flying through it, so its falling blocks no longer sweep across the
  lens. The bot's play passes the flash rules on GL and WebGPU (at most three flashes in a second over its first
  three levels, and over about nine on GL). The flash sweep gets two new entries: the bot's first two levels, and a
  control that brings back the old cameras (`dm set CAM_CONTROL 1`) and must fail. The sweep's Destructo entry now
  runs: it plays the first level through the pad script instead of naming a script gate, which the sweep skips.
- **Ember Throne**: the motion check measures again. Its pad script now holds East to skip the guide's welcome, since
  the rules wait while that scene plays. It passes on GL and WebGPU, and the procedural build's run still fails
  every check. The hair check's sail control keeps the 0.63.0 robe under `build/controls/`, so a test machine
  without the repository's history gets it with the build.

## 0.65.0

- **Every game** moves to cartwheel-engine 0.88.0. The engine's water draws the line where things meet it from the
  water itself, so the program tables of the four games that draw water (beatsync, destructo, detexto and Ember Throne)
  are generated again; the other tables are unchanged. Every game builds, passes its cart smoke, art, version and prompt
  checks, and has no missing program state on GL or WebGPU at any preset or preset switch.
- **GL particles** now simulate in a fragment pass instead of transform feedback. Sparks, smoke, flames and bursts in
  every game draw on GL as they do on WebGPU, and the flash sweep passes on both for every entry it can run.
- **Ember Throne**: in the marsh, the hero's legs show through the water down from the surface instead of being cut
  off at it, and a dark slab that covered the bottom of the screen near the water is gone. The bot's journey
  gate, the hair and garment check for every figure that wears them and the grass walk (flicker excess 4.01) pass on GL and
  WebGPU.
- **Skinned figures on GL** cost less main-thread time: the engine packs bone matrices with each render call. The GL
  velocity pass draws only the meshes that moved, and the meadow's grass cells no longer go through it.
- **Destructo**: the dam's water gate passes on GL and WebGPU.

## 0.64.1

- **Every game** moves to cartwheel-engine 0.86.0 (no program table changes): every game builds and passes its cart
  smoke, art, version and prompt checks and starts and draws natively on GL and WebGPU; jewels, lanternfall, pinball,
  skate and towers pass a native WebGPU gate each. Ember Throne passes its gates on GL and WebGPU, the hair and garment
  check, the grass walk (flicker excess 4.05, as in 0.64.0) and the depth-fighting check.
- **Ember Throne**: the meadow's GL frame is a little lighter. The engine's GL velocity pass now uploads the moving
  figures' and grass cells' previous poses in one go, which takes 0.10 to 0.18 ms off that pass at 1080p High on a
  desktop card (WebGPU unchanged).
- `tests/emberthrone-perf-passes.mjs --compare` prints the other build's passes too, pass by pass, from the same rounds.

## 0.64.0

- **Every game** moves to cartwheel-engine 0.85.0 (no program table changes): every game builds and passes its cart
  smoke, art, version and prompt checks, and starts and draws on native WebGPU (the engine's new settle wait after
  loading); jewels, lanternfall, pinball, skate and towers pass a native WebGPU gate each. Ember Throne's far foes now
  sample their clips at the update divisor it already set (the engine's `cw_animtree_advance` honours it).
- **Ember Throne**: the Tidecaller's robe swings like cloth. Its front panels were skinned to the thighs all the way to
  the hem, so a thigh raised on a stair or swung through a turn about at a run stood a whole panel out as a stiff board
  (its hem rose to 1.8 times the robe's length, past the hips). Each front panel now hangs from a chain of its own
  (`tools/chars/robe-front.mjs`, seven chains in all), so a raised knee lifts the cloth and it falls back; the hem rises
  at most 0.62 of the way to the hips and the legs stay inside (21 mm at most, as before).
- **Ember Throne**: no more dark streaks on the robe. They were shadow acne: the double-sided cloth cast its shadow from
  both faces at the very depth of the cloth it shades. The figures' cloth now casts from its back faces and the sun's
  shadow lookups sit 5 cm off each surface; the share of the lit cloth that steps against its neighbours falls from
  about 28% to 17%.
- **Ember Throne**: the meadow's grass is the game's own curved tuft (`tools/make-grass.mjs`, set in the scene so it
  loads with it): twelve blades in the engine tuft's proportions, each turning over through its upper half, with a far
  level of its own, no blade lying in another's plane (the depth-fighting check). It shimmers less in motion than the
  engine's tuft (flicker excess 4.05 against 4.5 on GL and WebGPU, the bar 4.64). The depth-fighting check names a mesh
  with no name of its own by its material.
- **Ember Throne**: the meadow draws without the depth pass first, which there cost more than it saved (0.43 ms less on
  GL and 0.50 on WebGPU at 1080p High on a desktop card, the same picture); every other region keeps it.
- `tests/emberthrone-hair.mjs` measures the robe's hem (its control is the 0.63.0 robe on the same poses) and its shading
  from native-scale crops (its control is the 0.63.0 shading), and writes its crops without ImageMagick.

## 0.63.0

- **Ember Throne**: the meadow reads as a sward. Twice the grass tufts (fourteen a square metre) out to 20 m, each
  dissolving at its own distance into its far level of detail (the engine 0.84 scatter crossfade) instead of shrinking
  away, each varied less (0.2) so the field no longer speckles in motion, and a short curled turf under them within 8 m
  of the eye (`tools/make-grass.mjs`), where bare ground showed between the tufts. `tests/emberthrone-grass-walk.mjs`
  skips the guide's welcome before the walk (the story kept the hero on the road), and the probes that put another
  mesh on the grass now replace the layer (a live scatter keeps the mesh it loaded first), so its 0.51.0 baseline is
  real again; GL and WebGPU pass (flicker excess 4.56 against a bar of 5.08) and the 0.59.0 grass, the control, fails
  (6.08). The turf costs under a tenth of a millisecond of GPU time on the meadow (GL 0.06 ms, WebGPU 0.09 ms
  on a desktop card, six interleaved rounds).

## 0.62.0

- **Ember Throne**: the Tidecaller's legs no longer come through her robe. The floor-length robe is now open down the
  front (about a sixth of its round at the hem, a third at the waist) and swings on five chains of four bones round its
  sides and back like the lancers' coats; its front panels go with the thighs, and a stride or a knee raised on a stair
  steps out through the opening. Over the hair test's run the legs came up to 44 cm out through the closed robe; through
  the open one at most about 2 cm. `tests/emberthrone-hair.mjs` now measures the legs as drawn against the cloth (the
  figure's glb skinned from its recorded skeleton, `tests/lib/robe-legs.mjs`), with the robe's old rig and the closed
  robe's build as controls that fail it. Its hair rest bar is no lower than the figure's own idle jitter at the head (the
  clips' 30 Hz keys move the body in two-tick straight pieces, 0.2 to 0.44 mm at the head; the hair keeps a third to a
  half of that, a thirtieth of a pixel at the play camera), with slack undamped hair as the control that must fail it.

## 0.61.0

- **Every game** moves to cartwheel-engine 0.84.0. Beat Sync's program table gains one state the engine's variant
  closure now asks for (a double-sided material over the low water); every other table regenerates unchanged. No game
  here uses game-tree search, title items, the recorded pointer channel or mesh opacity, all opt-in; the scatter
  crossfade and the matte GRASS tuft touch Ember Throne alone.
- **Pinball**: the table select changes table at once. A change used to rebuild the whole table in one frame, freezing
  the screen for one and a half to two and a half seconds per press while presses piled up; every table is now built
  behind the loading screen and a change only switches which one is shown. A chooser at the foot of the select names
  the table (TABLE n OF 3) between two arrows with the d-pad and flipper glyphs of the device in hand, and its arrows
  and play line take taps and clicks. D-pad down no longer starts a game on the select (it counts the players there).
  Check: `tests/pinball-table-select.mjs` on GL and WebGPU picks and plays all three tables on the pad alone; its
  control, the 0.60.0 cart, fails it.

## 0.60.0

- **Every game** moves to cartwheel-engine 0.83.1 (no program table changed; cart smoke, version, art and prompt checks
  pass on all nine).
- **Ember Throne** gets a voiced story with choices: the wanderer wakes to a guide who sends them for the wardens' keys,
  and the wardens were guarding something else entirely. 73 voiced, subtitled, skippable lines (engine story and speech
  modules), shrine keepers whose lines react to what happened (falls at a warden, keys held, a second player), a choice
  over each beaten warden to spare or take its fire, and two endings. Faces speak: jaw, mouth, brows and expressions move
  with each line on the wanderer, the wardens, the bosses and the guide. Boss fights open on a cinematic intro, phase
  changes cut to a short react shot, and a finisher plays an insert and a slow pull back; the camera never shakes.
- **Ember Throne** combat: a guard that takes a quarter of a blow and parries one pressed as it lands, an ember meter
  spent on an all-round strike (right trigger; guard is the left trigger), a spared warden you can call into the King's
  fight, and boss trials from the pause menu.
- Checks: the rules test (parry, block, meter, special, assist, trials, each with a control that fails), gates
  emberthrone-story, -story-skip, -reactive and -boss-intro on GL and WebGPU with controls, emberthrone-journey with its
  pins unchanged.
- **Ember Throne**'s lancers' coats swing with the body. Each coat hangs on five chains of three bones round its sides
  and back, from a seam at the waist set clear of the thighs; the cloth and its hem are skinned onto the chains, which
  the engine links across into one open cloth (skirt mode) that a stride spreads. Capsules on the thighs, the shins and
  the feet keep the legs inside it; the cloth takes eight passes a tick (with four, a panel came 70 mm into a thigh on a
  turn about). On the pad script (run, stop, turn right, stop, turn about, stop) the coat flares 0.40 to 0.58 m on a
  stop and falls under a tenth of that in 32 to 51 ticks; at rest it shakes by 0.24 mm or less (root mean square), and
  a leg comes at most 1.4 mm into it.
  tests/emberthrone-hair.mjs covers it, with native-scale strips of the whole figure, and a new control: the coat's
  chains on their own, not linked (legs 90 mm into the coat). The Tidecaller's robe keeps its 0.57.0 rig: on its
  springs the outfit's legs came through it and its cloth creased between the chains.
- Checks on this change, on cartwheel-engine 0.78.2 with a Release cart: the hair test on all five figures with its
  controls, native-scale strips of the lancer's whole figure through each turn and stop, and cart smoke.

## 0.59.0

- Every game on cartwheel-engine 0.78.2, every program table generated again for it, now with each material's
  variants (every environment and preset it can switch into), so no state is left to draw without a program.
- **Ember Throne**'s terrain asks for the rotated and scaled ground blend by name (`uv_blend`), which the engine no
  longer turns on by itself.

## 0.58.0

- Every game on cartwheel-engine 0.77.0, every program table generated again for it.
- **skate**'s hair swings. The ponytail, a fall of hair down the back, the headband's tails and a cap's tufts lag
  behind a pivot, a carve, a pop or a landing, sway and settle back to their hang, kept out of the head and the upper
  back (cartwheel-engine's SpringBone3D on the two hair bones, which the rider's own pose now leaves to it).
- The pause menu has the game's own items while you play: **skate** Restart run and Change park (back to the setup),
  **towers** Restart map and Choose map, **destructo** and **detexto** Restart structure and Choose structure (back
  to the select screen; the shots so far are not judged or saved).
- **skate**'s control hints of a run's first seconds are no longer drawn under the pause menu, and **detexto**'s pause
  plate reaches the prompt line, so the longer menu stays on it.
- Checks on these four games, on cartwheel-engine 0.77.0 with Release carts: skate's and towers' gates on GL and
  WebGPU; destructo's play, controls and newcomer gates; detexto's one-bit menus at 100% and 200% text with their
  controls; cart smoke, version and prompt checks. Each pause item was played through on romdev with the pad (restart,
  then back to the choice). destructo's loading and water gates time the CPU and went over on a machine under a load
  of about 50; the build before this change goes over the same way there.
- **Ember Throne**'s canyon floor is broken up by its own art: darker strata cropping out in thin broken bands across
  the sand, darker stretches where the sand lies thin, and twice the stones of elsewhere (a second layer of the same
  stones on the canyon floor alone, so every other region places its stones as before). The canyon's luma spread is
  55.9 over its five look frames against the look check's 55 (0.53.0: 54.0).
- **Ember Throne**'s grass bends aside round the players and the meadow's foes as they walk through it and stands up
  again over a second and a half behind them (cartwheel-engine foliage movers, `bend` 1.1). Each tuft is wholly lit or
  wholly in shadow (`shadow_at_root`), and the rim of a figure's shadow in the grass no longer carries a fine dot
  pattern in a run: at the same framing it has 19.5 isolated dots a thousand pixels, against 44.1 on cartwheel-engine
  0.76.0's screen-door fade.
- **Ember Throne**'s clips advance at the end of the game's tick and the engine solves the look and the feet again on
  that pose the same tick (`cw_skeleton_modifiers_refresh`), in place of a tree hook before the modifiers. The head
  stays on the locked foe within 4.2 degrees on average and on the threat within 11.3 when free (were 4.9 and 13.8).
- **Ember Throne**'s feet are planted at every pace, a run's included (they were let go above a walk). In the motion
  check's run no leg bone turns more than 16 degrees in one tick beyond its neighbours (38 with the engine's turn limit
  off, `CW_TEST_FOOT_NO_RATE=1`).
- **Ember Throne** no longer draws every figure for one frame in its rest pose after a jump ahead or a respawn: a
  figure made on a load poses its first tick.
- **Ember Throne**'s stone density maps are made from the terrain's tables at each start and written for the engine to
  read (they were packed images). tests/emberthrone-stones.mjs's control is now the same cart with the map never
  written, which must fail.
- **Ember Throne**'s grass shrinks away at the edge of its range and at its level of detail change, for now (`fade_mode`
  SHRINK): on cartwheel-engine 0.77.0 the dithered cross-fade draws both levels of a tuft whole through the band, two
  surfaces in one plane that fight for the depth test (150 pairs in the world). The grass goes back to the dither with
  the engine release whose cross-fade draws no coincident levels. In motion the band changes no more frame to frame
  than on 0.76.0, and the grass costs the same.
- Ember Throne's motion check takes `--env` for switches the cart reads (the engine's controls among them).
- Checks on Ember Throne, on cartwheel-engine 0.77.0 with Release carts: gates on GL and WebGPU, grounding, flash,
  perf (16 of 16 under 4.5 ms; its controls fail), the look of all eight regions at five frames each, the motion
  check against the procedural build (which fails), the depth-fighting scan (no pairs; its control and selftest fail as
  they must), cart smoke and version.

## 0.57.0

- **Ember Throne**'s hair and beards move with the body. The lancers' and the Tidecaller's long hair hangs on five
  chains of three bones round the back and the sides, the wayfarer's two locks on two bones each (her buns stay tied),
  and the warden's and the Ember King's beards on one short chain at the chin. The character build finds each chain
  down the middle of the hair's own shell and weights the hair along it; the crown, the fringe and the jaw line stay on
  the head. In the game a SpringBone3D after the head's look swings them. The tips lag behind the head on a turn, a
  start or a stop, then settle back to where they hang. They are kept out of the skull, the jaw, the neck and the tops
  of the shoulders by capsules the size of each figure's own skin. Measured on the pad script (run, stop, turn right,
  stop, turn about, stop): the long hair swings 16 to 28 cm on a turn and settles 35 to 42 ticks after a stop, and the
  locks and beards swing 4 to 9 cm and settle within 30 ticks. At rest it shakes by about 0.2 mm at most, and no joint goes
  more than 1 mm into the body (the old rig, hair carried by the head, put the lancer's hair 44 mm into his shoulders).
  A 0.41 m step up a ledge in one tick moves the hair with the body instead of flinging it.
- **Ember Throne**'s robe and coats have their bone chains in the rig, from the waist: eight of four bones round the
  Tidecaller's robe, five of three round the coats. They carry no weight yet, and the cloth stays on the legs as built
  until their springs settle on these figures.
- tests/emberthrone-hair.mjs: each figure's hair or beard on the play camera through a pad script in one romdev call,
  the player wearing each figure in turn. The turn swings, the settle after each stop, the jitter at rest, the deepest
  point in the body, and native-scale strips round the head. Controls, each failing its own check: the old rig (the
  springs off), the springs without collisions, and slack undamped chains. A beard never reaches the neck even
  without collisions, which the check reports. The springs cost under half a microsecond a figure over its other
  skeleton modifiers (13 us a figure on the Steam Machine).
- **jewels**: the pause menu has New board, a fresh board with the score from nothing (the best is kept), on the pad
  or by a tap. The first cascade of a game no longer stalls a frame on WebGPU: the shockwave's programs are made on
  the first frame the effects pass runs (`cw.pass_builds` holds flat in play, 48 from the title on, where it grew from
  46 to 48 at the first big clear), and every glyph the panel and the gains can show is made under the loading screen
  (the cascade counter's first letters cost about 35 ms of CPU in that frame). New gate `jewels-newboard`, with
  Resume as its control.
- **pinball**: the pause menu in a game has Restart game (the same table and players from the first ball) and Change
  table (back to the table select); a game left either way keeps no score. New gates `pinball-restart` and
  `pinball-change-table`, with Resume as their control.
- **lanternfall**: Settings has the game's own row, Leaves lost: every blow (the default), every second blow or every
  third blow costs a leaf of health, saved with the settings and applied at once, in play too. New gate
  `lanternfall-assist` (debug field `game.assist`), stepping the row the other way as its control.
- Checks on these, on cartwheel-engine 0.76.0 with Release carts: every gate of jewels, pinball and lanternfall on GL and
  WebGPU, natively and in the cart on romdev, the new ones with their controls; jewels' flash check on GL and WebGPU
  (its two strobe controls fail); the perf gates of the three games on a Radeon RX 7600 (jewels 1.87 ms GL and 1.90
  WebGPU, bound 4.2; pinball 2.18 and 1.38, bound 4.1; lanternfall 2.37 and 2.42, bound 4); jewels' play frames the
  same as before to the pixel; cart smoke, version and prompt checks.

## 0.55.0

- Every game on cartwheel-engine 0.76.0, every program table generated again for it.
- **beatsync**'s fades end cleanly. On 0.76.0 a fade's end frames cost what the fade itself does: the arcade maze into
  one bit no longer has two frames 2.6 ms over at its end, and the metal hall into the rock stage, the lava into the
  metal hall and the half blocks into the metal hall have no end-frame spike. So the arcade maze and one bit fade into
  each other again, and the GL fade bound in the hitch check is held again.
- **beatsync**'s hitch check holds that no engine pass (post, looks or backdrops) is built in play after the warm-up,
  read from the engine's `cw.pass_builds`. Its control, the cart with no prewarm, must build passes in its fades, and
  it does (26 on GL and 39 on WebGPU).
- Known issues:
  - every twelfth frame of a style whose world lights the field costs about 5 ms more GPU on the 890M (the
    environment's filter makes a cube of at least 256 texels a face for a 64-texel capture), an engine cost;
  - on WebGPU an occasional fade frame reaches 8 to 11 ms on a Radeon RX 7600 (in 890M units). It lands somewhere
    else in each run, from pauses of the host, and is neither the game nor the engine, so the WebGPU fade bound is
    printed rather than failed. Every frame of the tour stays under 16.7 ms on GL and WebGPU.
- Checks on this release, on cartwheel-engine 0.76.0 with Release carts, on a Radeon RX 7600 (GPU times in 890M units):
  - beatsync's hitch check on GL and WebGPU: 30 style changes, the arcade maze into one bit among them, with no frame
    over 16.7 ms. The worst GL fade frame was 5.8 ms, under the 8 ms bound. Its control, a cart with no prewarm, must go
    over, and it does.
  - beatsync's fade ends, each fade run whole: the arcade maze into one bit, the half blocks and the lava into the metal
    hall, the night sea into the grid, and the metal hall into the rock stage. Each fade's end frames cost what the
    fade does.
  - beatsync's readability (4:1) in every style, each with its control, and the one-bit HUD in ink and paper, with its
    control.
  - beatsync's style fades against the flash rules, with the one-frame cut control; the song-length flash check, with
    its strobe controls; and the note footprint, with the old-shapes control. All three ran on this release's own
    build.
  - The program table at every preset, with its control.
  - Every game's cart smoke, version and prompt checks.
## 0.54.0

- **beatsync**'s arcade maze is back in the readability gate. The engine fixed the half blocks that drew a flat colour
  as a checkerboard of two palette entries (cartwheel-engine 0.71.1), and the maze reads 7.88:1 on GL and WebGPU.
- **beatsync** asks the engine to prewarm the glass roads' sharp reflections behind the loading screen
  (`cw_post_prewarm` with ssr and ssr_backdrop on), so the first style that turns them on in play builds nothing.
- **beatsync**'s style cost table was checked again with the new `tests/beatsync-cost.mjs`. Every style was held for
  180 frames at High on a Radeon RX 7600 (GL and WebGPU), and the means were fitted to the table's Radeon 890M figures
  over the 17 other styles (0.3 ms rms). One bit is 4.4 ms (4.3 on WebGPU), lava 1.5 and metal 3.0, so the table
  stands. The earlier 8.1 ms for one bit and 5.05 ms for lava into metal were readings of an 890M at a low clock. Lava
  and metal held half way cost 4.0 ms (3.4 on WebGPU), under their sum less the field.
- **beatsync**'s hitch check lists every fade frame over its 8 ms bound, with its frame in the run, the fade and how far
  into it, and keeps the run's per-frame series in `out/beatsync-hitch/`.
- Known engine issues on cartwheel-engine 0.71.2, held until the engine release that fixes them:
  - a world that lights the field is captured whole on the frame its environment comes on at a fade's end;
  - an engine look leaving at a fade's end costs one or two frames over the frames round it (the arcade maze into one
    bit: two frames 2.6 ms over), so the scheduler still keeps that pair apart;
  - every twelfth frame of a style whose world lights the field costs about 5 ms more GPU on the 890M (the
    environment's filter makes a cube of at least 256 texels a face for a 64-texel capture).
  The hitch check's fade bound stays held. Every frame of its tour stays under 16.7 ms on GL and WebGPU.
- On WebGPU an occasional fade frame reaches 8 to 11 ms on a Radeon RX 7600 (in 890M units). It lands somewhere else in
  each run, from pauses of the host, and is not the game's or the engine's.
- Checks on this release, on cartwheel-engine 0.71.2 with Release carts, on a Radeon RX 7600 (GPU times in 890M units):
  - beatsync's hitch check on GL and WebGPU: 32 style changes and no frame over 16.7 ms; the worst GL fade frame
    was 5.9 ms. Its control, a cart with no prewarm, must go over, and it does.
  - beatsync's readability (4:1) in every style, each with its control, and the one-bit HUD in ink and paper, with its
    control.
  - beatsync's style fades against the flash rules, with the one-frame cut control.
  - The song-length flash check, with its strobe controls.
  - The note footprint, with the old-shapes control.
  - The program table at every preset, with its control.
  - Every game's cart smoke, version and prompt checks.

## 0.53.0

- Every game on cartwheel-engine 0.71.2, with every program table regenerated for its shaders.
- **Ember Throne**'s grass is the engine's foliage. Each tuft has twelve curved, tapering blades, and there are seven
  tufts a square metre (there were two). Each tuft takes its own shade, from dry yellow to deep green, and is rooted in
  the colour of the ground under it. The blades are lit the same from both sides and bend in the wind, with gusts that
  travel over the meadow. Out to 16 m, the tufts dissolve over their last 6 m and cross-fade into their far level of
  detail, so none pops or shrinks. The picture is now antialiased in time (TAA), which the grass's fades and edges are
  made for; under FXAA the dense blades shimmered.
- **Ember Throne**'s meadow is no longer one flat green. The near ground's brightness varies over 30 m features, and
  25 m swathes run drier yellow-olive or darker blue-green. The grass layer and the tufts are a little less saturated.
- **Ember Throne**'s ground: the layers meet through a softer height blend, so the speckled rims are gone, and the
  paving stands up in parallax within 12 m. The keep's moss grows up through the paving's joints
  and fades at its edges; it was solid green patches. The keep's light fills the shade of its walls, so the lock-on
  fights' frames keep the look's mean brightness without washing out the sunlit paving.
- tests/emberthrone-grass-walk.mjs: the hero walks off the road into the meadow on a pad, in one romdev call, on GL and
  WebGPU. The grass's flicker over the ground is held to the 0.51.0 grass's on the same ground and walk: at most 1.2 times
  it (GL 4.82 against 4.18), over 6.7% of the picture where the old grass covered 0.9%. One-frame pops are reported.
  Control: the grass cut off hard at 9 m must fail, and does (5.89). This is a changed bar: a fixed bound of 4 no
  longer fits, because the meadow's new variation raises every run's figure, the old grass's included.
- Known look miss: **Ember Throne**'s canyon reads a luma spread of 54.5 against the look check's 55. The lock-on
  fights frame a wide, even sand floor. 0.52.0 passed on only 3 frames, so this is not shown to be a regression; the
  canyon's own art will break up that floor.
- tests/emberthrone-tufts.mjs is retired. Its slow camera walk can no longer tell the hard-cut grass from this grass,
  so its control passed. tests/emberthrone-grass-walk.mjs replaces it.

## 0.52.0

- **Ember Throne**'s lock-on camera steps back and to the side. It swings a little off the line between the hero and the
  foe, with the hero on the left and the foe clear past the right shoulder, and pulls back until both whole bodies fit
  with a margin (the engine's exact framing), easing in and out over a third of a second. Up the stick still walks at
  the foe. Through the motion check's fight, the hero now covers a quarter or more of the foe in 5 of 530 frames (it
  was 518), and fills 31% of the frame's height on average (it was 56%).
- **Ember Throne**'s figures turn their heads. The clips now advance in the engine's node phase, before the skeleton
  modifiers, so the look and the foot placement shape the pose that is drawn. Before, the clips wrote over every solve,
  and the head never followed what it fought. Locked on, the head is 5 degrees off the foe on average (it was 15). Free,
  it looks at the threat in front: a foe winding up at it first, else the nearest foe on the hunt within 9 m. A roll
  takes the head with the body. Foot placement runs at a stand and a walk, and fades out in a run.
- **Ember Throne**'s heroes come back to their guard. The sword stand's arms ride over the walks while a figure fights,
  so after a roll, a hit or a cut the hands return to the guard (10 cm from it after a recovery, where they were 21 cm).
  Running free still swings the arms.
- **Ember Throne**'s blade ribbon starts at the tip of the sword in the hand, as the clip swings it, through the ticks
  where the blow is live. It used to start on an arc of the rules round the body, about 2 m from the blade.
- **Ember Throne**'s meadow moss stays green at a glancing angle. It is as matte as the grass (roughness 0.9, was 0.55),
  so the sky's sheen no longer turns it pale like snow.
- **Ember Throne**'s stones fit their rock. Each one has a single box the shape of the rock, in place of a tree's 3 m
  trunk and a crown that stopped the camera. Stones grow on ground up to 28 degrees (it was 70, which put them on cliff
  faces) and never at the brink of a drop: a density map the game makes from the terrain's tables, shipped as
  textures/terrain/stones_density.png and checked at every start. 455 stones remain, and every scattered stone and
  pebble is on the ground (worst 0 cm).
- New checks, each with a control that must fail. tests/emberthrone-lockon.mjs: the foe is whole on the screen and
  clear of the hero; control: the 0.51.0 camera. tests/emberthrone-trail.mjs: the ribbon is within 6 cm of the sword's
  tip; control: the 0.51.0 ribbon. tests/emberthrone-stones.mjs: the bodies fit the rock, no stone is on steep ground
  or over a drop; control: the 0.51.0 stones. tests/emberthrone-moss.mjs: the moss keeps its saturation at a glance;
  control: the 0.51.0 moss. tests/emberthrone-motion.mjs now also measures the head's aim, locked and free, and the
  hands' return to the guard; control: 0.51.0.

## 0.51.0

- **Ember Throne**'s ground, in all eight regions. The grid of straight seams is gone: every terrain texel took a
  random uv turn in 4 m blocks, and the engine reads the turn from the nearest texel without blending, so each block
  edge drew a line across the ground; the turn is now 0 everywhere (the engine's own stochastic tiling breaks the
  repeat). The eight layers are CC0 photo-scanned PBR sets from Poly Haven and ambientCG (grass, snow, the paths'
  packed earth and gravel, the canyon's cracked sandstone, rock, the marsh's moss and mud, paving, the keep's burnt
  earth; see the game's CREDITS), graded to each region's palette by tools/make-ground.mjs: any faint step at their
  edges healed, their tile-sized patches taken out, height stretched for the engine's height blend, roughness set per
  ground (no glossy lawns), 1024 square so nothing is resampled; three of the old generated layers did not tile at
  their edges. The cliffs and steep banks use the engine's side detiling. The larger stones are the game's own rock,
  and pebbles lie on the paths, the canyon floor and the keep's hill (all on the ground: 5 719 scattered stones and
  pebbles, worst 0 cm).
- **Ember Throne**'s grass tufts are the game's own blade mesh: six curved blades a tuft, each its own height, lean
  and shade, dark at the root in the grass's colour so the base melts into the ground, normals bent up so they light
  like the ground, both faces drawn with the same normals (the engine's built-in tuft was five flat spikes with a pale
  tip, half of them lit from below); they vary in size and turn, and shrink away over their last 10 m to 15 m, where a
  blade would be thinner than a pixel and shimmer.
- **Ember Throne**'s keep carries its complementary accent in its own art, whoever stands in it: cold teal moss in
  patches over the warm ash of its hill, and in its paving (small patches whose rim the height blend fills from the
  joints first); the paving a little lighter. With no figures on screen (`ADV_PROBE_NOCHARS`) the keep's
  five frames read a 5.1% accent (4% bar) at a mean luma of 108.
- tests/emberthrone-ground.mjs (frames from tests/emberthrone-ground-shots.mjs: the auto cart on romdev, its new
  `groundcam` debug command holding the camera over each region's ground): no seam and no repeat in any region, and
  every layer tiles. Controls: the 0.49.0 ground (seam lines in every region), its layers laid plainly (a repeat the
  measure must see) and its layer textures must fail.
- tests/emberthrone-tufts.mjs: the camera walks slowly over the meadow and the spire's downs on GL and WebGPU; the
  tufts' frame-to-frame flicker over the ground's own stays under 4 of 255. Control: the 0.49.0 tufts
  (`ADV_PROBE_OLDTUFTS`) must fail.
- Checks on this change, on cartwheel-engine 0.70.1: Ember Throne's cart builds; its smoke, version and prompt checks;
  grounding; the ground check (seam peaks 0.38 to 0.43 in the eight regions against 0.73 to 0.93 before), the tuft
  check on GL and WebGPU (flicker excess -11.0 and -14.0 against 15.8 to 22.0 for the old tufts), the look check in
  all eight regions and in the keep with no figures, and the flash check. On 0.67.0, before the pin moved: its rules,
  gates and soak. The perf gate measured on another GPU: every place well inside its bound, 0.05 to 0.17 ms over the
  0.50.0 ground.

## 0.50.0

- **Ember Throne**'s characters move on captured motion instead of keyed poses and sine loops. The clips come from
  Quaternius' Universal Animation Library 1 and 2 (CC0), on the same rig the cast is built from: the sword stance,
  walk and jog, the three-cut combo with its recoveries, the dive roll, the hits, the knock-down and get-up, the kneel
  at a shrine, the flask, the chest, the push, and the foes' chop, overhead, lunge, shield dash and hook. The clips
  the libraries lack are made from their motion (tools/chars/blender/build_anims.py): the sidesteps are the walk
  turned at the hips with the chest kept forward, the back walk the walk run backwards, the heavy (and the bosses'
  spin and lariat) the wide cut whipped round a full turn with the hips leading, the back step the library's hop; only
  a boss's roar is keyed, its joints staggered. The packer retargets them onto each figure (`.cwimport`: its legs,
  its stance, its planted feet), each figure carrying only the clips its kind plays.
- Every figure is on the source rig's full skeleton (three spine joints, the shoulders, every finger joint, the toes)
  instead of the old 23-bone one.
- Each figure runs an AnimationTree: a 2D blend space of the stand, walk, run, back walk and both sidesteps by its
  velocity in its own frame (each clip at its own ground speed, eased through starts, stops and turns, the cycles in
  step), every action a one-shot faded over it and timed so the blow still lands on the rules' hit frame, a blow
  playing out its follow-through while the body stands, leans into turns, starts and stops, the chest, neck and head
  turned toward what it fights (LookAtModifier3D), the feet's IK eased on and off. The rules are unchanged.
- The Ember King's cape is cloth (Cloth3D on his chest bone) that swings and settles.
- tests/emberthrone-motion.mjs: the motion measured from the bones on romdev (the game's motion recorder) through a
  pad script (run, stop, turn, a lock-on fight with sidesteps, a combo, a roll, a heavy, a back step, a back walk) and
  the bot at the Ember King's throne: the joints of a cut break one after another (sync 0.36, peaks spread 2.8 ticks),
  no pop at a clip change (13 degrees at most), the cape swings and settles, the trunk leans into a turn (0.78
  correlation), the stand has no sine-loop joint. The control is the procedural build, which fails every check (sync
  0.92, peaks on one tick, pops of 27 degrees, a still cape, no lean, 8 of 12 stand joints pure sines).
- Checks on this change: Ember Throne's rules (and their 13 controls), soak (won at 19.7 minutes, its control
  failing), flash, grounding, its gates, and its perf gate on the 890M (GL and WebGPU) and on another GPU. The look check
  passes in seven regions; the keep's complementary accent reads 3.7% against its 4% bar (4.4% before): in two of its
  five frames a moving figure no longer stands where it did, the palette is unchanged.
- **beatsync**: the worlds are mirrored in the glass roads. The night sea, the synthwave grid, the rock stage and the
  metal hall light the field (cartwheel-engine's backdrop `environment`): each world is captured from its camera and
  the dark glass under the rivers reflects it, its share following the fade. The road stands for a floor going away,
  so its normals lean back like a floor's and it mirrors the world beyond it (the sea's horizon and harbour lights,
  the grid's sun, the stage's lamps), not what is behind the camera; in those four styles the screen-space reflections
  take the backdrop's picture too (`ssr_backdrop`), faded with the style. The stage's spots and the metal hall's sweeps
  have lamps with glowing lenses, so the lights show in the reflections. A capture waits while two worlds fade (its
  faces and its filter were a millisecond more a fade frame and a spike of three on a Radeon 890M), and the world coming
  in lights the field once its fade is over (a world shown with its environment on is captured on its first frame);
  captures are 64 texels a face over twelve frames. Other styles keep the studio of soft boxes the field reflected.
- **beatsync**: the one-bit style's HUD and prompts are in its two colours, ink and paper (cartwheel-engine's one-bit
  edges and two-colour prompts), fading with the style: the colours move to the ink as the print comes in and the
  one-bit edges come on at half way. A judgement is told apart by its word and its shape: Perfect in an ink frame,
  Good plain, Miss struck through. tests/beatsync-styles.mjs holds that style's HUD to its two colours (every pixel of
  its boxes ink or paper over eight frames of play, ink on paper 17.9:1, the three judgements apart by shape) with a
  control that must fail (the coloured HUD over the print).
- **beatsync**: the metal hall is a lit showpiece: paneled steel walls down both sides with slim pilasters of cool
  light and a gold rail, a ceiling of rows of light strips receding into the distance, a tall fluted far wall with
  slots of light, warm strips along the floor at the columns' feet, the sweeping lamps in view; the deep space nebula
  has form (its billows lit from one side and shadowed on the other, dark lanes of dust, bright threads along its
  folds); the night forest's fireflies are larger, each in a soft glow of its own; the synthwave grid has the sun's
  glow on its sky, long wisps of cloud lit pink from below, streaks of light running in along its lines, and its sun
  in the roads; the rock band has hands (a palm, fingers of three joints and a thumb, each curled to its grip: fists
  round the sticks and the mic, fingers on the neck, a pick at the strings).
- **beatsync**: the sea's water is made in code (cartwheel-engine now draws and reports a node a world gets while the
  game runs), the scene-file workaround gone. The scheduler's style costs are measured again with the reflections
  and its fade budget is 7.2 ms (the club lasers into the rock stage, allowed before, drew 8.1 to 8.5 ms a fade frame);
  the hitch check's tour makes only changes the scheduler could make and holds every fade frame to 8 ms of GPU (in
  Radeon 890M units: a remote lane's GPU times through its fit). A fade into or out of a two-colour print (one bit,
  amber, newsprint) takes twice as long, and the streak milestone swells in over a quarter second; from the results
  straight into a song the field and the HUD come up over half a second (they came up in one frame). On the release
  carts, GL and WebGPU: every style change's frames under 16.7 ms of CPU and GPU (worst CPU 8.0 / 7.6 ms, worst GPU
  5.8 / 8.5 ms), the GL fades under 8 ms (worst 5.8); the control with no prewarm goes over (126 / 256 ms).
- **beatsync**: the engine now draws every world and look once under the loading screen (cartwheel-engine 0.70), and
  the game asks again for the worlds it builds in code and its looks; the game's own prewarm stays for what that does
  not cover yet (the night sea's first showing on WebGPU, a world's first environment capture). The hitch check's
  control turns both off (`env CW_TEST_NO_PREWARM=1`, which the game reads too).
- **beatsync**: known engine issues on cartwheel-engine 0.70.1, an engine fix is coming: half blocks on a palette
  under TAA can draw a flat colour as a checkerboard of two entries (the arcade maze's readability is held out of its
  gate until then: 7.9:1 on 0.67.0); a fade between the arcade maze and one bit costs more than its two looks and spikes as it
  ends (the scheduler leaves that pair out); a fade out of an engine look can cost more than its two pictures (on GL,
  half blocks from the lava into the metal hall take 8.2 to 9.2 ms a frame on a Radeon 890M), and on WebGPU a frame
  where an engine look starts or ends its blend can take up to about 9 ms of GPU there (the hitch check's 8 ms fade
  bound is held; every frame stays under 16.7 ms).
- Every game on cartwheel-engine 0.70.1 (prewarm of backdrops and looks, fog over transparent surfaces, one-bit 2D
  edges, particle start angles): the program tables of beatsync, Destructo, Detexto and skate take the new states
  for transparent surfaces in fog.

## 0.49.0

- **Detexto**'s whole picture is two colours under its 1-bit looks. The engine's menus (loading, title, pause,
  Settings, the Graphics page) draw in the look's ink and paper (`cw_shell_desc.two_colour`): no see-through dimming,
  each line of text on a paper plate over the picture, one-bit text edges, the selected row an ink plate. The HUD, the
  result card, the structure select and the pause screen's controls card draw with one-bit edges
  (`cw_r2d_set_one_bit`, outlines in the paper) and their button prompts in the same two colours
  (`cw_prompt_set_two_colour`); plates and frames are square on whole pixels and a colour under half alpha is left
  out. Every pixel of those screens is the look's ink or paper, at 100% and 200% text, on GL and WebGPU. Changing the
  Look in Settings changes the menus on the next frame; ASCII keeps the engine's menus with the selected row on a
  white plate. Dither warm's ink is 255 229 189 on 9 8 6, the bytes its picture already showed.
- **Detexto** at 200% text: the HUD, the result card, the structure select and the pause screen's controls card lay
  their lines out by their measured size, so nothing overlaps and the plates and boxes grow round the text; the
  structure select shows as many rows as fit and wraps long names; the boxes behind the engine's menus grow with the
  text.
- tests/detexto-dither.mjs: the menus check covers the title, the HUD (aiming, and over the result card), pause,
  Settings and the Graphics page in every 1-bit look at 100% and 200% text: every pixel exactly ink or paper, each
  line's ink within 8% of the blended text's coverage, with controls that must fail (the menus and HUD in their own
  colours and edges, `MENUS_TWO_OFF 1`; one-bit edges cut at 0.95 coverage); a Look change in Settings shows in the
  new colours on the next frame, and ASCII turns the mode off.
- Every game on cartwheel-engine 0.67.0 (from 0.64.1). The program tables were current. Checks on this pin: every game
  builds; the program survey of all nine dual carts on GL and WebGPU hosts at every preset (no state missing; the GL
  host's no-seed player run of Destructo and Detexto never leaves the loading screen in 900 frames, on 0.64.1 as well);
  the cart smoke, version, art and prompt checks of all nine games; every other game's frames in play and in its pause
  menu byte for byte the same as on 0.64.1, GL and WebGPU (the engine's new two-colour and one-bit drawing is off unless
  a game asks); skate's gates and look check and beatsync's style survey (the games that hide nodes); Detexto's look
  gate and its flash check, GL and WebGPU, each with its strobe control failing.

## 0.48.0

- **beatsync**: nothing in a backdrop reads as a note. The arcade maze's bright critters and the pellets down its rivers
  are gone; faint trails of light run its halls instead, a cell a beat, turning at the junctions. Lit windows are tall
  narrow panes, street lamps wide low glows, the forest's and the desert's moons crescents, the fire's ground glow and
  the lava's embers dimmer. The readability check finds each style's most note-like shape with the field hidden and
  holds it under half the notes' own contrast (its control, the old maze, must fail). A new style, **Metal hall**:
  brushed steel plates, chrome columns ringed in gold, gunmetal beams, all reflecting the hall's light, two lights
  crossing it slowly in time with the music.
- **beatsync**: every river's note is as big a target. The bass note is a triangle (it was a flat bar across its
  river, about four fifths of the others' area) and the synth's a square, each of the same area as the round kick and
  the clap's diamond; their gems a triangular prism and a square slab. tests/beatsync-footprint.mjs counts each river's
  note pixels on black from the play camera (its control, the old bar, must come out smaller).
- **beatsync**: no stutter when the style changes. A world or a look drawn for the first time made its programs,
  pipelines, particle buffers and targets on that frame (20 to 350 ms the first time each style showed), and the fire
  restarted its particles every time it came back (85 to 350 ms each time). Now every world and every kind of fade is
  drawn once behind the loading screen before a song (now over black: the changing worlds showed round its panel),
  and a world that leaves comes back where it left off.
  tests/beatsync-hitch.mjs times every frame of two rounds of all the styles fading in and holds each to a 60 Hz frame
  of CPU and of GPU, on GL and WebGPU (its control, a cart with no prewarm, must go over).
- **beatsync**: twenty-one styles. Eight new here (and Metal hall above): **Aurora** (curtains of aurora folding
  and rippling slowly over a snow field, dark pines, a far range under snow), **Deep space** (a nebula of glowing
  gas, three depths of stars, a ringed planet lit from the side with a thin atmosphere, dust streaming past),
  **Rain city** (towers lit window by window, neon blade signs, rain, the wet street a mirror of it all with rain rings on it), **Night forest** (moonlit pines,
  shafts of moonlight, low mist, fireflies glowing up and down), **Underwater** (caustics dancing on the sand, shafts
  from the rippling surface, kelp swaying, a school of fish, bubbles, the water thickening with distance), **Desert
  night** (dunes under a low moon in amber dither), **Newsprint** (the rain city in ink on paper) and **Lava** (rivers
  of lava creeping toward the camera and a volcano pouring lava, in half blocks). The older styles reworked:
  **Fire** is walls of real flame (curtains of tall licking tongues with white-hot feet, from a flame flipbook baked
  by `tools/bake-flames.mjs`, under a sky of smoke that now draws: a map that repeated one way only was skipped); the
  **Rock stage** frames the band closer, rims each player with the back light and moves them more (hips swaying, the
  weight shifting, the nod deeper in loud stretches, the singer's free arm out to the crowd); the crowds at the club
  and the stage dance, hands going up as the music gets louder, and are rimmed against the haze; the **Synthwave
  grid**'s sun sits half set and its roads are near opaque (notes 6.6:1, from 4.8:1); the **Night sea**'s near swells
  are navy; **Clean**'s valley opens onto a massif with two great snow-shouldered horns. The scheduler never fades
  between two worlds whose costs add up to more than 8.5 ms on a Radeon 890M (the worst fade measured at High: 7.1 ms
  GL, 6.2 ms WebGPU). tests/beatsync-styles.mjs holds the notes to 4:1 (from 3:1) in every style, each with its own
  readability control, and each style's fade in and out to the flash rules with its one-frame-cut control. The program
  table covers every world's draws at every preset (the programs gate also reads the cart log's NOT DRAWN states: a
  world's states reached the engine's list only from 0.65.1).

## 0.47.0

- **beatsync**: the styles rebuilt as a showcase. Every backdrop is now a world of its own behind the field
  (cartwheel-engine's Backdrop nodes, `backdrops/*.cwscene`): Fire is a canyon of fire walls receding to a burning
  horizon over cracked, glowing ground, under smoke lit from below, with an ember storm and heat shimmer; Club lasers
  is a club in haze with laser fans sweeping over the crowd and three moving heads throwing volumetric beams; Clean is
  a lit landscape where the other track rises as hills beside a valley with a still river under a low sun and a
  procedural sky; the Synthwave grid gains stars and wire mountains, and its land is a dark skyline with lit tops.
  Four new styles: **Rock stage** (a band of four skinned players, guitar, vocals, bass and drums, playing loops on
  the beat with their hands placed on their instruments, under moving spots in haze, an LED wall and the crowd in
  front), **Half blocks** (the engine's half-block look over the grid, dissolved in and out) and **Arcade maze** (an
  original style after the early arcade maze games: a maze of double neon walls riding toward the camera with star
  critters in its halls, the rivers as corridors with a line of pellets down each, in chunky pixels on a small
  palette) and **One bit** (the rock stage in the engine's ordered dither at its display stage: every pixel warm white
  or near black in a Bayer cross-hatch, outlines from the depth). The **Night sea** is back in the rotation: the
  engine's water lit by the moon with no procedural sky, its path glittering down the swell. Every style but the
  characters draws the field lit: notes as gems (an orb, a diamond, a capsule, a prism) that glow their colour and
  catch the field's lights, a soft halo under each, glowing banks and gates, roads of dark clear-coated glass; the
  field's lights take each backdrop's colours and sweep slowly. A fade between two worlds keeps the one going out
  under the one coming in (a straight cross-fade, never more than two drawn). The multiplier and the streak callout
  sit under the middle judgement with a clear gap: they no longer overlap it. Debug requests `style pin`, `hud old`,
  `bdcam`, `bdset`. tests/beatsync-styles.mjs adds the HUD check (no two lines of HUD text drawn over each other;
  control `hud old 1`) and plays each style on a fresh start of the song. A world out of sight is hidden as well as at opacity 0, so it does not tick (its particles pause). Every game on
  cartwheel-engine 0.64.1. Near
  its gate a gem gives way to the note's flat shape. The flash fixes found on the way: the half blocks draw each
  square's mean colour (stepped colours jumped as a light passed), the laser fans sweep over eight bars and stop short
  of the camera, the arcade maze's pellets stand still and its walls ride a cell every two beats, the grid and the
  half blocks leave the land out between two players' roads. The duo gate's covered-river control draws its cover in
  front of the lit notes; the streak's drain is a deeper red.

## 0.46.0

- **Detexto** draws its 1-bit looks with the engine's one-bit dither (`cartwheel/look.h`) at the display stage: last,
  on the finished picture, one dither pixel a screen pixel, with the game's own tone (the landmark's hues by their
  value, the grey world a little darker with its highlights kept, a light unsharp mask, depth outlines, gamma and
  contrast) and the desert levels' lift of the landmark against its sand. The game's own dither pass and its shaders
  are gone. Every pixel of the 3D picture is still ink or paper on GL and WebGPU and nothing crawls with the camera
  still. The picture keeps 0.44.0's tone (within 0.8% of full scale over 16x16 pixel blocks, 1.3% on the dam); the
  dots themselves are the engine's blue noise and Bayer matrices, so about a fifth of single pixels differ (a third in
  Dither grid). Dust, smoke and the plume stay at half opacity under these looks. The pass costs about 0.57 ms on
  WebGPU on a Radeon 890M at 1080p (Dither grid 0.64; the old pass 0.40). ASCII stays the game's own pass: it draws
  its characters at the output's size from a scene rendered at 35%, and the engine's looks draw at the scene's size.
- **Detexto**'s menus (title, pause, Settings, the Graphics page) show the selected row as a white plate with black
  text instead of the yellow accent, and the Graphics page's backing box is wide enough for its rows. The rest of the
  shell's menus still dim the picture behind them and draw their other rows in white at 85%, so a menu screen is about
  90 to 93% ink and paper (as in 0.44.0).
- Detexto gates: tests/detexto-dither.mjs also checks the menus (the selection style on every screen and their share
  of ink and paper), and its crawl control is the engine's `CW_TEST_LOOK_CRAWL`, sent with the load. New
  tests/detexto-look-compare.mjs: the same scenes against another build, tone and single pixels, with a flat-tone
  control that must fail.
- Every game on cartwheel-engine 0.64.0 (from 0.60.0). The program tables were regenerated and came out unchanged.
  Checks on this pin: every game builds; the program survey of the dual carts of beatsync, destructo, detexto,
  lanternfall and pinball on GL and WebGPU hosts (no state missing; the native survey was not rerun); the cart
  smoke, version, art and prompt checks of all nine games; Destructo's, Detexto's and Emberthrone's water byte
  for byte the same as on 0.60.0 (each lit by its procedural sky, which the engine's new water lighting leaves
  alone); the flash check of real play in each Detexto look, GL and WebGPU, each with its strobe control failing.

## 0.45.0

- **beatsync**: firmer haptics. A miss is a 120 ms bump at about half strength (was a faint 90 ms one), a broken
  streak a little stronger, and losing the crowd a long buzz that tapers over about 1.35 s on every playing pad (was
  300 ms on the first pad only). New gate: tests/beatsync-haptics.mjs (no rumble in the count-in, a bump a miss, the
  loss's three steps).
- **beatsync**: the tempo on the shoulders goes from 50% to 150% (was 70% to 130%). The tempo gate also checks both
  ends: every note Perfect at 50% and at 150%.

## 0.44.0

- **Detexto** is drawn in one bit by default: every pixel of the 3D picture is black or white at the screen's full
  resolution, a blue noise dither anchored to the screen (a still camera gives a still picture), after a tone step that
  reads the landmark's hues by their value, sharpens edges lightly and outlines every silhouette from the depth. The
  HUD and the game's own screens are in the same two colours; the structure select draws solid tiles with the choice
  inverted. A new Settings row, **Look** (saved), picks **Dither**, **Dither warm** (warm white on near black),
  **Dither grid** (an ordered cross-hatch) or **ASCII**, the neon characters as before. The desert levels lift the
  landmark against its sand, so one lit from behind no longer reads darker than the ground; dust, smoke and the
  collapse plume draw at half opacity under the 1-bit looks, so a structure reads through them. The pass costs about
  0.3 to 0.5 ms a frame on a Radeon 890M at 1080p (GL and WebGPU); the scene renders at full size under the 1-bit
  looks (ASCII keeps 35%). New gate: tests/detexto-dither.mjs (two colours, the patterns, no crawl with a still
  camera, the Settings row; each with a control that must fail), on GL and WebGPU. The launcher art and the README's
  picture are taken in the new look. The cart smoke check counts a dithered two-colour picture as a picture (two
  colours, each a real share of the frame); a blank or single-colour frame still fails.

## 0.43.0

- **beatsync**: visual styles that change with the music. A style is a look (the ASCII pass on or off), a backdrop, a
  palette and the field's params; the song changes style at phrase boundaries (every 8 bars) and at drops, faded over
  2 beats (a drop's over 1, never under half a second), each song starting in the neon characters and keeping its own
  order. Six in the rotation: Neon characters, Clean (the same land, plain, its tops lit), Fire (the engine's baked fire
  flipbook, embers, heat haze), Synthwave grid (a grid floor to the horizon, a striped sun, the land as see-through
  mountains), Terminal green, Club lasers (three fans sweeping slowly through haze, spot lights in a fog volume). A
  Night sea style on the engine's water is built and held out of the rotation until the water draws at night without a
  procedural sky. The rivers, notes and gates never fade; every coming note rides in a dark pocket, and a style with a
  backdrop lays a dark road under each river. **Visual style** in Settings: all styles or one. Debug request
  `style <name|index>|auto|next|cut|readctl|tour`.
- **beatsync**: no regular flicker on a run of eighths: a run on one river draws at 60%, and each river keeps its own
  judgement word under its gate instead of one word hopping from gate to gate on every hit (Test Groove on Hard read
  0.029 against the 0.02 bound).
- New gate: tests/beatsync-styles.mjs (every style shown, a still and motion frames saved for review; the notes at least
  3:1 against their river in every style; romdev's flash check through every fade; controls: no roads or pockets with
  dim notes, every change a one-frame cut).
- Every game on cartwheel-engine 0.60.0 (Settings rows of the game's own).

## 0.42.0

- **beatsync**: the shoulders change the tempo while a song plays: L slower, R faster, 5% a press from 70% to 130%,
  on either pad, with the pitch kept (cartwheel-engine 0.59.1's time stretch). The HUD shows the BPM as played and
  the percent; the count-in shows the two buttons. The notes, the clock and the judgement follow the tempo (the windows
  stay the same in real time) and a hit scores times the tempo. The two-lane game plays on West and South only. New
  gate: tests/beatsync-tempo.mjs (in time at 120%, the kick heard where the clock says, the pitch kept).
- Every game on cartwheel-engine 0.59.1.

## 0.41.0

- **beatsync**: long song names fit their boxes everywhere. In the song list a long title gets a little smaller and then
  ends in an ellipsis, clear of its BPM; the selected song's panel shows the whole title on up to two lines (the lines
  under it move down); the difficulty screen's heading, the box during play and the results do the same as the list.
  Never smaller than the engine's text floor.
- beatsync's song tools: `tools/measure-sustains.mjs` measures how long the bass and the other track hold their
  notes in packages already made (how many ring a beat or more, a song and a minute), the question before held notes
  are charted.

## 0.40.0

- Engine v0.58.0 (from v0.57.7): a game can add its own items to the shell's pause menu; leaving the pause menu starts
  play on the next tick (a press no longer carries into play). The program tables stand as they were.
- **beatsync**: Start during a song offers **Choose another song**, straight back to the song select (on the same song),
  without quitting to the title.

## 0.39.0

- **beatsync**: one player's two lanes sit closer together (3.2 either side of the middle, from 4.2): their busy
  notes are drawn dimmer since 0.36.0, so the closer rivers stay under the flicker bound on the densest groove (0.013
  against 0.02; at 2.8 it was 0.028).

## 0.38.0

- **beatsync** finds its songs in its own assets when it starts: every `songs/<id>/song.json` the host lists
  (wasmcart `_filelist.txt`), in `songs/order.txt`'s order then by artist and title. A cart unpacked to a folder gets
  a song by having its folder dropped into `assets/songs/`, no rebuild. Up to 512 songs (bests are kept for the first
  32 played: the shell caps a game's save at 6 KB).
- A song may carry its vocals (`vocals.ogg`, `tools/make-song.mjs --vocals`): the game plays them as recorded, on their
  own bus, never reacting to the player. The songs that ship are instrumental.
- beatsync starts the mixer itself with 12 streams (a song's five tracks while the last one fades out) and updates it
  each frame: the shell's 8 ran out on a change of song with five tracks, and the new song started silent.

## 0.37.0

- Engine v0.57.7 (from v0.57.2): the join screen centres its seats for any number of players, program tables stamped
  with the extension sources they were made from (the build stops on a stale one), values a program lacks reported by
  the program survey, the clustered lights' shadows drawn from each view's own casters in a split screen drawn in one
  pass. Every program table is regenerated and stamped on the new engine.
- **beatsync**'s join screen draws its box behind each seat where the engine now puts the seats
  (`cw_shell_join_seat_rect`), centred under the heading; it had copied the old layout, which sat both seats on the
  left half. **Ember Throne** and **Lanternfall** (two players) get the centred seats from the engine.
- Checks run on this pin: every game builds (native and dual carts); cart smoke of all nine games, cart art (its
  no-cover control caught), cart version (its rewritten-version control caught) and the prompt check of every game;
  the program survey of every app, native (every preset and the switches between them, GL and WebGPU): no state
  missing, and of every dual cart on a GL and a WebGPU host: no state missing and no value set for a program that
  lacks it. The check cart `destructo_check` draws no 3D frame and has nothing to survey; Destructo's and Detexto's
  unseeded player runs were still on their loading screens at the survey's frame count (as v0.36.0's carts are) and
  were read at their title screens instead, nothing missing. Skate's one-pass gate (`tests/skate-onepass.mjs`, two and
  four players, GL and WebGPU) against v0.36.0's build: 0.0000% of the pixels off at frames 600 and 1400, both
  controls failing (vignette 46.9 to 48.0%, masks 2.7 to 3.3%). beatsync's gates (`beatsync-song`, `beatsync-menus`,
  GL and WebGPU, controls failing) and the two-player gate (`tests/beatsync-duo.mjs`, GL and WebGPU, all five
  controls failing). The water of Destructo and Detexto (the harbour level) and Ember Throne (the marsh) against
  v0.36.0's carts on GL and WebGPU: the same to the pixel, against a control 6 frames later that differs in 10 to 63%
  of the pixels. The join screens of beatsync (no seat joined, both joined), Ember Throne and Lanternfall looked at on
  romdev at native scale on GL and WebGPU: the seats centred under the heading, beatsync's boxes behind them.

## 0.36.0

- **beatsync** plays with one or two players. One player chooses three lanes (kick, clap, bass, as before) or two
  lanes: the **drums** (kick and clap, the hats on the clap) or the **groove** (bass and the **synth**, the record's
  chords, stabs and lines, now playable). Two players each play a pair on their own pad, each on their own road (two
  highways side by side, two vanishing points, the land between them),
  each at their own difficulty, each with their own streak and multiplier (a miss breaks only your own, on your
  road), one score and one crowd; left or right swaps the pairs, both press
  ready. Play opens the join screen (Start plays alone), and a second pad can also join with one press on the song
  select or the difficulties.
- Two lanes play on West or the left shoulder and South or the right shoulder, both always live; East stays the
  three-lane bass. A touch device gets the host's gamepad overlay, which now shows the shoulders too.
- The two-lane charts carry more notes a button than the three-lane game at the same level (Easy on the eighths,
  Medium eighths on both hands, Hard sixteenths), and never fewer than the three-lane chart gives those parts. All six
  songs are re-charted with them (song.json `pairs`); their three-lane charts are unchanged byte for byte.
- Each player's notes are judged in their own difficulty's windows, a press counts only for its own player's lanes,
  and the pad that missed rumbles. The results show each player's part and accuracy. One player's bests are kept for
  the three lanes and for each pair (an older save keeps its bests and calibration).
- The rivers glide to the layout chosen on the difficulty screen; the synth has its own colour in every palette and
  hexagon notes. One player's two rivers sit further apart than the three-lane game's: two rivers of dense notes in
  one sixth of the screen were a regular flicker (0.027 against the 0.02 bound on the densest groove; now under
  0.005). With two players the streak badge sits between the two roads, clear of the judgements. On two lanes the busiest rivers' notes are drawn dimmer (the clap, which carries the hats on the
  eighths, at half light; the groove's bass on its Hard sixteenths and the synth less): the densest drums flickered at
  0.043 and the densest groove at 0.036, both now under the bound. With two players each has their own Perfect,
  Good or Miss under their own road (one word jumping between the roads on every hit blinked at 0.039). A part nobody plays sits at full in the mix; the synth played makes
  the other track a lane.
- New gate `tests/beatsync-duo.mjs` (GL and WebGPU): the autopilot plays Test Groove as two players at two
  difficulties (and swapped) and as one player on each pair, every note hit, each player's notes exactly their
  pair's chart; two pads reach two-player play through the menus; pad 2 alone hits player 2's notes and none of
  player 1's; every river each layout shows is lit over its gate in the picture. Controls: the counts held to the
  difficulties swapped, only one player ready, each player on the other's pad (`padswap 1`), a river not shown drawn
  dark where it rests (`rivers hidden draw`, which covered the three-lane clap river in a first build); player 2's
  miss breaks player 2's streak and not player 1's (control: one shared streak, `sharedstreak 1`). The flash check adds the drums and the groove on two lanes and two players on four rivers,
  played whole on Hard. `check-songs` holds the two-lane charts (control: each pair cut to just under its rules,
  caught on every pair and level), and the chart unit tests cover them. The menu inputs of the gates go through the
  join screen.

## 0.35.0

- **beatsync** draws only what tells the player something. The ring on every kick of the record, the sparks on every
  clap, the bass waveform along the bottom and the field of glyphs following the loudness are gone: each repeated
  what the player already heard.
- **beatsync** shows the music coming: beside the rivers, out to the screen's edges, a landscape of characters that
  is the other track (the chords, pads, stabs and synth lines the player does not play). It is a row every half beat
  riding down with the notes, so a loud stretch rises on the horizon before it is heard and a break flattens the land
  ahead. A row rises with the track's loudness and its bass, mid and treble laid outward; it takes the colour of the
  harmony sounding then, so a chord or key change is a new colour travelling toward the gates; stabs light its ridge
  and a chord change runs a crest along it. A faint sky above the horizon holds the harmony sounding now.
- The song tooling analyses the other stem once per song (`tools/lib/look.mjs`, song.json `look`): loudness, tone,
  harmony on the circle of fifths and how clearly it sounds, the beats where it changes, bass/mid/treble per half beat
  against their own average, and the stabs. `make-song.mjs --look-only` adds it to a package from its source without
  touching the charts or tracks; all six songs have it. `check-songs` makes the look again from the decoded other
  track and holds every beat's loudness to it (control: the look moved by two beats fails). Unit tests against known
  chords and the synthetic song's one chord a bar, with controls.
- **beatsync**'s streak is where the eyes are: the multiplier (x1 to x4) and a bar of the hits to its next step sit
  under the middle gate. The streak charges the banks with light from the gates up, to the horizon at x4; each step
  sends a band of light up the rivers; every 50 is called out. A streak broken after a multiplier drains back down
  the banks in red, its lit pieces fall away, the pad rumbles, and "streak N lost" shows what went.
- New gates through romdev on GL and WebGPU: `tests/beatsync-land.mjs` (every row drawn is the song's analysis, the
  land changes with the music and the picture follows it; controls `land off` and `land flat` fail) and
  `tests/beatsync-streak.mjs` (the same deterministic run with and without the streak's picture: the charge shows and
  reaches the far end at a streak of 50, the break shows in red; control: the run without it against itself). The
  flash check meters the multiplier band and the drain, with a break in its run.
- The land passes the photosensitivity check over whole songs. A row every half beat passing one point of the screen
  was a regular flicker near 4 Hz (amplitude 0.10 on the densest song, the bound is 0.02). Now each row reaches down
  behind the nearer one (no dark gaps), keeps its roughness by column, does not fade below the gate and spreads its
  bands over a beat either side; its stab lights are soft. The land and the banks' charge sit under the rivers' light,
  and the streak no longer brightens the moving current. The bass bar, the most light a run of eighths passes the gate,
  is drawn a fifth dimmer than the round notes (0.023 down to 0.015 at its gate on the densest song).

## 0.34.0

- Engine v0.57.2 (from v0.53.4): what each split screen view draws said by masks, a split screen drawn in one pass
  with more of the passes (probes, SSR, SSGI, the depth prepass, distortion, the viewmodel, planar water), each view
  sent to the GPU as it is drawn on WebGPU and GL, a lens per view on a shared post chain, randomized sounds and
  interactive music, a sound's own loop points. The program tables are regenerated on the new engine (Destructo's,
  Detexto's and Ember Throne's water reads its view's rectangle).
- **Skate** draws its split screen in one pass: each player's sky dome sits round that player's camera and the tokens a
  player has taken are gone from that player's view only, said once a frame as masks of views instead of a hook run
  before each view, and the post chain is shared with its vignette kept in each view. At two and four players, GL and
  WebGPU, every preset (Very Low to Ultra), the frame runs in one pass. The picture is the old one: new gate
  `tests/skate-onepass.mjs` holds it to v0.33.0's build at frames 600 and 1400 (bots skating Sunnyside) within 0.3% of
  the pixels off the seams (measured 0.0000% to 0.0046%), with two controls that fail: one vignette over the whole
  screen (47 to 48%) and each view given the next view's dome and tokens (2.7 to 3.3%).
- Wall time a frame, Skate's release cart on a host that waits for each frame (romdev), v0.33.0's view hook code against one pass on
  the same engine, interleaved rounds, on a Radeon Navi 33 (the load printed was 4 to 5 from other work, so the
  medians carry noise):

  | backend | players | view hook ms | one pass ms | CPU ms | GPU ms | GPU clock |
  |---|---|---|---|---|---|---|
  | GL | 2 | 6.24 | 6.08 | 3.60 to 3.45 | 1.12 to 1.28 | 2260 / 2155 MHz |
  | GL | 4 | 9.61 | 7.71 | 6.09 to 5.00 | 1.86 to 1.95 | 2172 / 2034 MHz |
  | WebGPU | 2 | 6.41 | 6.63 | 4.26 to 4.06 | 1.40 to 1.47 | 2211 / 2278 MHz |
  | WebGPU | 4 | 10.62 | 10.63 | 7.06 to 6.89 | 1.76 to 1.66 | 1608 / 1579 MHz |

- Checks run on this pin: every game builds; the program survey of every app (native and dual carts, GL and WebGPU,
  every preset and the switches between them): no state missing; cart smoke of all nine games, cart art (its no-cover
  control caught), cart version (its rewritten-version control caught) and the prompt check of every game; Skate's
  gates (skate-auto, skate-play) on GL and WebGPU and the new one-pass gate; Destructo's play and newcomer gates on
  the new engine; the sea of Destructo and Detexto (a harbour level) and an Ember Throne run against v0.33.0's carts
  on GL and WebGPU: the same to the pixel in the water; Skate looked at on romdev at native scale: two players with pad
  play (each view's sky round its own camera as it turns, the vignette in each view) and four bots (a token taken by
  one player gone from that player's view and still in another's, against a control that swaps the views' tokens). No game uses the sampler loop points the new audio reads (none ships a
  WAV) or motion blur.

## 0.33.0

- **Towers** gives stars: a map held earns one, two with the core at 10 or more, three when no creep reached it. Three
  stars sit on the top line beside the core's count, and each one dims over half a second as the core falls past
  what it asks, so a player sees what a leak cost while it happens. The win card grows the stars won in one after
  another and says what the next one asks ("the core at 14 of 20: let no creep reach it for the third star"); the map
  screen shows the map's best, the total ("STARS 12 OF 90") and the three rules. Each map keeps its best in the save,
  after the two fields the save already had, so a save from before keeps its maps and starts with no stars (the
  shell keeps the bytes both sizes hold since engine v0.51.0). New gate `tests/towers-stars.mjs`: an old save keeps
  best map 7 and 9 maps won with no stars (control: another save version with no migrate hook starts over and
  fails), and through romdev on GL and WebGPU map 1 held from a core of 20, 14 and 6 gives 3, 2 and 1 stars and saves
  them (control: stars shown but never written, saved 0, fails). The HUD overlap gate passes with the wider top line
  (every case and sweep on GL, its 20 px control failing) and the flash sweep's towers-boss stretch passes on GL and
  WebGPU.
- **Pinball**'s chrome balls, post lamps and flashers throw small four-ray stars where a lamp's highlight burns
  (the engine's glints, threshold 1.5, short rays; off on Low and Very Low). The flash sweep's storm stretch (three
  balls, every shot pulsing) passes on GL and WebGPU, with its 8 Hz strobe control failing.
- Tried and not kept: motion blur on Skate and Destructo. The blur follows the camera's motion, and in both games the
  camera moves with what the player watches: in Skate the park smears in every turn while the skater, board and
  wheels stay sharp, and in Destructo the field softens in every camera glide while the flying blocks hardly move
  between two frames. Neither looked better. Jewels keeps its own star glints: the engine's glints at any threshold
  either flood the board with soft crosses on whole highlights or leave it bare, where Jewels' pass puts one small
  star on the brightest facet of a patch.

## 0.32.4

- Engine v0.53.4 (from v0.50.3: reflection probes and probe grids captured with their own camera's light under
  clustered lights and cascaded sun shadows, a probe captured once no longer dark on WebGPU, materials take up to 8
  shading parts, a shell save that grows at its end keeps its old bytes, TAA on moving things, the first GL frame
  drawn again). **Pinball**'s chrome ball now mirrors the lit table: its reflection probe (clustered lamps, captured
  every third frame) was lit with the main camera's light data and showed a dark disc; on romdev the ball in the
  plunger lane averages 115.1 levels where it was 103.6 (a disc 30 pixels across), GL and WebGPU within 0.01 of
  each other, its lower half now showing the lit table where it was dark.
- **Towers** on Very Low asks the new engine for one more draw state, its rim-lit instanced bodies under the plain
  shading (`standard+vcol+instbig+fog2+icol+l2001+xcluster_plain_rim`); the table has it now (Tint accepts all 22
  WebGPU programs), where without it those bodies would not be drawn. Through romdev the auto cart on Very Low reports
  no missing state on GL or WebGPU; the old table reports that one.
- Checks run on this pin: every game builds; the program survey of every app of every game (27 apps, GL and WebGPU,
  every preset and the switches between them): towers gained the one state, every other table unchanged, and Skate's
  and Towers' six apps surveyed again on v0.53.4 with no missing state; cart smoke of all nine games, cart art (its
  no-cover control caught), cart version (its rewritten-version control caught) and the prompt check of every game;
  towers' gates (towers-match, towers-build) on GL and WebGPU; pinball's probe-lit ball on romdev against v0.32.3's
  cart on GL and WebGPU at native scale; the skinned characters of Skate and Ember Throne and Towers on Very Low
  looked at on GL and WebGPU; Jewels, the one game with TAA, with its stones rocking and swapping: the board the same
  as v0.32.3's on WebGPU pixel for pixel and on GL within one level on 9 pixels (its stones are traced in a pass and
  carry no motion of their own, so the new TAA terms never apply).

## 0.32.3

- **beatsync** hits feel like hits: every hit bursts at its gate in the river's colour, shards thrown up and out and a
  ring opening out, bigger, faster and whiter on a Perfect. It swells in and fades over half a second (the flash
  checks pass on the densest songs played whole).
- **beatsync** shows each judgement in one colour on every river and on the results: Perfect green, Good turquoise,
  Miss red (they took the river's colour before).
- **beatsync**'s bass is heard: hitting or missing a bass-lane note changed nothing audible. A bass-lane note made from
  the other track in a break (20 to 70% of them) acted on the silent bass track; it now acts on the other track, which
  sits lower between hits in those stretches, so a stab rings on a hit and is cut short on a miss (7 dB in the mids).
  The real bass, 8 to 11 dB under the drums, now sits lower between hits and a hit lifts it over the record, so a miss
  is 10.5 dB under a hit in the low end (it was 6) and a hit stands 2.7 dB over the record (it was 0). New gate
  `tests/beatsync-bass.mjs` measures the whole mix, with the old levels (`bassmix old`) and the old routing
  (`othersrc 0`) as controls that must fail. song.json marks a note made from the other track with `o: 1`.

## 0.32.2

- **beatsync** Medium plays the bass: every song's Medium chart had almost no notes on the bass river (Test Groove
  1, the others 8 to 11% and only in breaks), because the drums own every beat and the chart picker gave each bar to
  them. Medium now keeps at least one real bass note in every bar where the bass plays, placed where it costs the
  drums least: 25 to 49% of Medium's notes are bass, with the kick and clap still there. Easy stays kick and clap;
  Hard is unchanged. The six songs are re-charted from their sources (tracks byte for byte unchanged), and
  `tools/check-songs.mjs` fails a Medium chart under 15% bass in a song with a bass line (control: the chart with
  its bass taken out).

## 0.32.1

- **beatsync** is forgiving: the judgement windows were 35 ms for Perfect and 70 ms for Good on every difficulty, so a
  player had to hit almost the exact moment, and any delay in the sound path (a browser, a TV, a wireless speaker)
  ate the whole window. They are now 75 and 150 ms on Easy, 55 and 110 on Medium, 35 and 85 on Hard. A wrong button
  no longer misses the note it was meant for: it breaks the combo and that note can only be Good, so a slip is
  forgiven and mashing every button scores Good at best with no multiplier.
- New gate `tests/beatsync-forgiving.mjs` through romdev on GL and WebGPU: a player pressing 50 ms late on average
  with a 50 ms spread and a slipped thumb every 15 notes clears the first song on Easy (accuracy 0.70 or better) and
  Medium (0.55 or better). Controls that must fail: the same player under the old judgement (the crowd leaves on
  Easy) and a masher on every button (no Perfect, no combo).

## 0.32.0

- **beatsync**'s rivers recede in true perspective: each is a road going away toward a horizon above the screen, its
  far end high up and a quarter of its width at the gate, the current, banks and beat lines fading into a haze there.
  A river shows twice the beats it did (Easy 8, Medium 6.4, Hard 5.2), packed toward the horizon, while a note covers
  its last beat within about 10% of the distance it did, so the timing reads as before. Notes take the road's
  perspective: small far off and growing all the way to the gate, with no brighter burst on the beat (their light
  near the gate grows only with their size), and the flash checks pass on the densest songs.
- **beatsync**'s mix answers the player: between hits the kick, clap and bass sit a little under the record with
  their top softened, and every hit punches its part to full and opens it, falling back over a quarter second (on
  Easy the kicks you play stand about 4 dB over the ones you do not). A miss now drops only the part missed, about
  13 dB with a low-pass, and it comes back by itself over a beat or at the next hit, so a few misses never empty the
  mix; the other track and the song's level never move in play.
- **beatsync** never keeps a player waiting: play starts 8 beats before the first note of the level chosen (after the
  count-in), and the five songs are re-charted so no level leaves more than two bars without a note: in breaks
  and intros the charts play what is there (claps and hats on the clap lane, bass onsets, and where the drums and bass
  are silent the other track's chords and onsets on the bass lane), and every level's first note comes within a beat
  of the song's first sound. The song tooling enforces it (`make-song --charts-only` re-charts a package without
  touching its tracks; `check-songs` holds the longest gap and the first note, a chart with a 30 s hole as its
  control). If a wait of more than three bars remains, the banks fill with light as it passes
  and a countdown over its last four bars says when the notes come back.
- New beatsync gates through romdev, each with a control that must fail: `tests/beatsync-depth.mjs` (notes grow from
  the far end to the gate in every lane, twice the beats on screen, the last beat's distance; controls: every note one
  size, notes shrinking as they come), `tests/beatsync-mix.mjs` (from the recorded sound: a kick miss dips only the
  kick and it recovers, the clap, bass and other tracks within 0.5 dB; a hit kick stands 3 dB over an unplayed one;
  controls: a miss that ducks every lane, the reward off), `tests/beatsync-wait.mjs` (every song and level starts
  within 8 beats of its first note; the wait indicator shows in a long wait and is gone once notes are back;
  controls: songs played from the top, the indicator always up). New launcher art and README picture.

## 0.31.0

- **beatsync** plays on a note highway: three rivers of neon characters side by side, laid out as the buttons sit, the
  kick on the left (west), the clap in the middle (south) and the bass on the right (east), so which button a note
  wants is where its river is. Each river is a current streaming down to a gate near the bottom; a note rides it down,
  nearer and larger as it comes, and reaches the gate on its beat, condensing from `+` to `#` to `@`. A hit blooms the
  gate and surges the river, a miss dims the river until the next hit, and a streak brightens the scene. Easy shows
  four beats of each river, Medium 3.2 and Hard 2.6, so Easy reads furthest ahead, and draws its notes brighter; the
  timing windows are unchanged.
  The count-in shows each button under its river, and no button stays on screen in play. The title spreads the rivers
  round its box. A new gate, `tests/beatsync-layout.mjs`, presses each button alone and finds from the picture which
  river lit, on GL and WebGPU: west's left of south's left of east's, with the rivers swapped as the control that must
  fail. The look gate measures the play field between the HUD's columns, and the flash gate's picture check adds the
  densest song played whole on Easy. New launcher art and README picture.

## 0.30.0

- **beatsync**, a new game: a house-music rhythm game on three buttons. You play the kick, the clap and the bass of an
  instrumental house track on the three lower face buttons, and the song plays the way you play it: each part sounds
  at full volume while you hit it, and a miss ducks it with a short fade and low-pass sweep until your next hit. Notes
  are placed and judged on the song's audio clock (Perfect within 35 ms, Good within 70), with a timing calibration
  screen. Every frame is a step sequencer in neon characters (Detexto's ASCII pass): a ring per instrument turns with
  the song so each note reaches 12 o'clock on its beat, kicks send shockwaves of characters out from the centre, claps
  throw sparks and the bass is a waveform along the bottom. Six songs from 121 to 129 BPM, each on Easy, Medium and
  Hard, with scores, grades and bests saved. On a phone the host's on-screen pad shows the three lane buttons, the
  d-pad and Start. The song tooling (Node and WebAssembly, in `games/beatsync/tools`) makes a song from a stems file:
  it splits the drums, finds the tempo, beats and bars, picks onsets per lane, writes the three charts and proves the
  tracks sample-aligned; CI runs its unit tests and checks every song. Gates on GL and WebGPU through romdev, each with
  a control that must fail: sync (an open-loop bot gets every note Perfect on Hard; 50 ms late gets none), newcomer
  (a cue-reading bot with a human's timing error clears the first song on Easy on a pad), look, flash (the two
  densest songs played whole on Hard held to the photosensitive flash rules), programs, text, and the autopilot and menu gates;
  flash sweep entry `beatsync-hard`.

## 0.29.0

- On a phone or tablet the wasmcart host now draws the on-screen pad, from each cart's manifest `controls`, which the
  build works out from the game's bindings: Emberthrone, Lanternfall, Pinball, Skate and Towers list the pad parts
  they read. **Jewels**, **Destructo** and **Detexto** play by touch alone (tap or drag a jewel; drag to aim, tap to
  fire), so they declare `controls = none` and the host draws no pad over the board or the field.
- Engine v0.50.3 (in a cart the host draws every on-screen control and the engine claims no touch; a touch player's
  prompts show pad buttons; manifest controls from the input map; a level loaded in play under the loading screen).
  Every game builds and passes the smoke, art, version and prompt checks on it; through romdev a finger tap starts a
  Jewels game with no engine controls drawn, and Detexto renders on GL.

## 0.28.0

- **Detexto**, a new game: Destructo drawn as neon text. The same landmarks, launcher, ammunition, physics and modes
  for one to four players taking turns, with every frame turned into glowing characters on black. Each cell of a
  54-row grid takes the character whose shape fits the scene there (Fira Mono's glyphs measured in six regions, line
  characters for edges, a brightness ramp for flat areas), held against shimmer, in its material's neon colour
  (stone cyan, steel violet, glass mint, wood amber, red paint hot pink, gold yellow) over a soft glow; the world
  round the field is a dim matrix green. The scene renders at 35% of the output and the characters at its full size,
  crisp: at 1080p on a Radeon 890M (WebGPU) the GPU takes 1.33 ms a frame (4.42 ms with the scene at full size) and
  about 2 ms at most through a collapse. The HUD and menus sit in neon-edged boxes of 70% black, their text glowing
  at full opacity; the result card names the landmark. Gate `tests/detexto-look.mjs` and flash sweep entry
  `detexto-collapse`, on GL and WebGPU.
- Engine v0.48.0 (overlays draw at the output's full size over a scaled scene; `cw_quality_scene_scale`). Every
  game builds and passes the smoke, art and prompt checks on it, draws its HUD crisp at Resolution 50% (each
  game's bot through romdev), and Destructo's water gate passes (v0.47 changed the water).

## 0.27.1

- **Destructo**: new launcher art from the current game: the cover, background, title, icon and four screenshots show the lattice Iron Lady toppling, the Hoover Dam water spill, the Mount Rushmore faces and the Taj Mahal dome opening, in the new light.

## 0.27.0

- **Destructo**: a new light. The sun casts two cascades of soft shadows that now reach the whole scene (they cast nothing before), a sky light fills the shade with blue instead of black, ambient occlusion darkens the carved faces and crevices, a film grade gives warm highlights and cool shadows with more colour, and grass blades catch the sun. Each setting is tuned on its own. About 1 to 1.7 ms more GPU a frame.

## 0.26.1

- **Destructo**: a far finer Iron Lady. The Eiffel Tower is now a real lattice of 7 cm members (5,463 welded, was 1,057): corner posts, X-braced panels, arches clear of the ground, a deep frieze, platforms with railings, a tapering shaft, the cabin and a tapered spire. It still topples from every leg-out test (one shot sends it 1.4 m sideways in two seconds), and steel heaps now crumble away sooner after they land. A blind judge names it at 96 and 97 percent.

## 0.26.0

- **Destructo**: richer surfaces on every landmark. Stone, wood and steel bricks carry normal maps in four variants, and each stone brick carries a surface baked from the landmark's model: shading in recesses and carved relief, grime by height, long stains, light and dark courses, strata on the Hoover Dam cliffs and rust on the Iron Lady, all of which stays on a brick when it falls. The four Mount Rushmore faces now read in the surface itself (brows, noses, lips, cheeks, jaws). Frame cost is unchanged.

## 0.25.2

- **Destructo**: Hoover Dam and Mount Rushmore have 14 shots, 4 heavy balls and 4 charges. The aim path now keeps its size on screen from a high camera and ends in a large gold marker where the shot reaches the structure, so you can see where you are aiming on every level. The Hoover Dam camera sits lower and farther back, and the Mount Rushmore camera backs off so all four heads fit.

## 0.25.1

- **Destructo**: the Eiffel Tower and the Willis Tower topple again. Since 0.23.0 their finer bricks made them sit down when a leg or half the footing was shot out; both are back at their earlier brick size. One shot at one leg of the Eiffel Tower now sends it 3.35 m sideways in two seconds, and the Willis Tower with half its footing out tips 17.8 degrees. Mount Rushmore keeps its fine heads.

## 0.25.0

- **Destructo**: Mount Rushmore, rebuilt. The four heads are laid in 12 cm bricks, bonded and hollow so brows, noses and chins hold their shape, in pale carved stone on a rough granite mountain built of large blocks. The level opens straight at the faces from slightly below, and a charge on a head breaks it away as a lump that shatters. A blind judge names it from the frame alone in both views (97 and 93).

## 0.24.1

- **Destructo**: the Hoover Dam's gorge walls have larger blocks in their cores, 12% fewer static chunks with the same silhouette and surface.

## 0.24.0

- **Destructo**: the Hoover Dam, with water. A thin curved concrete wall with four intake towers and a crest road stands in a tall dark gorge with a big lake behind it, opened from downstream and above. Break the wall at its foot and the lake spills through the breach at once: a slow-motion beat on the first water, mist and spray, a surge that spreads down the valley as a flood wave, the lake dropping as it empties, and the pad rumbling with the flow. The water is up to 240 small bodies that run downhill, lose their energy and pool, and do not count toward the settle wait. A level can now set its own camera framing.
- A blind judge names the dam from the frame alone in both views, and a check with the dam left standing makes no water.
- Landmarks: 42 in all.

## 0.23.0

- **Destructo**: finer bricks. Thirty-one landmarks are built of smaller bricks, 1.4 to 2.8 times finer cells: Saint Basil's has 8,048 bricks (from 2,804), the Kremlin 4,642 (from 997), Notre-Dame 5,794 (from 2,093), the Pantheon 5,864, the pagoda 6,052, the Japanese castle 5,646 and the Taj Mahal 3,696. A blind judge still names each from the frame alone; Harbour Sails, Angkor Wat, Hagia Sophia, the Blue Mosque and the Atoms keep their older cells because the finer ones failed a check.
- **Destructo**: a collapse no longer spikes. Removing a piece from a bonded structure made the physics recompute its mass once per member, so a welded landmark's worst collapse tick took 100 to 700 ms; it is under 20 ms now (Notre-Dame 11.9 ms, Pisa 19.2 ms the worst), and the mean physics step on every landmark is under 7.3 ms on the check machine.
- Known: the human-like full sweep clears Golden Span 4 of 8 and Brooklyn Bridge 6 of 8.

## 0.22.0

- **Destructo**: only famous places. The four tutorial levels and the 26 other invented buildings are gone, and so is Christ the Redeemer; the level select is 41 real landmarks ordered by difficulty, and the first level is the Leaning Tower of Pisa with the first-use hints. The store art and screenshot show landmarks.
- Tests: the performance, hitch and flash checks run on the Taj Mahal; a newcomer clears the first level within par plus 4, with a control whose aim is far worse.
- Known: Notre-Dame's collapse costs more than a frame's budget on the check machine and the human-like full sweep clears Golden Span 4 of 8 and Brooklyn Bridge 6 of 8.

## 0.21.0

- **Destructo**: four more landmarks, 42 in all: Stonehenge (the lintels now lie along the ring instead of across it), Saint Basil's Cathedral, the Red Tower in Tokyo and the Temple of Heaven. Each is named from the frame alone by a judge in both views. Mount Rushmore is built of 0.28 m bricks now: the physics step averages 6.5 ms over four seconds after a charge, down from 12.4 ms.
- The block builder keeps aligned parts clear of each other, so seams no longer overlap, and the level check prints where the first floating block is.
- Held until they read at a glance: the Great Wall, Machu Picchu, Petra, Hoover Dam, Abu Simbel, the Sydney Harbour Bridge, Twin Spires, Neuschwanstein, Borobudur, Shwedagon, the Sagrada Familia and Mont Saint-Michel.

## 0.20.0

- **Destructo**: eight more landmarks, 38 in all: Mount Rushmore (four heads in pale stone on a rock mountain, built of 0.2 m bricks), the Kremlin (the Spasskaya tower with its clock faces and star, green tents, gold onion domes, a bell tower and the swallowtail wall), the Brandenburg Gate (six columns, a flat attic and the horse-drawn chariot), the Colosseum, the Atomium in Brussels, a Japanese five-storey pagoda, the Gateway Arch in St. Louis and the Brooklyn Bridge. Each is named from the frame alone by a judge in both views. The Colosseum no longer has the overlapping blocks that held it back.
- Held until they read at a glance: the Great Wall, Machu Picchu, Petra, Hoover Dam, Abu Simbel, the Sydney Harbour Bridge, Saint Basil's, Twin Spires, Stonehenge, the Red Tower and Neuschwanstein.

## 0.19.0

- **Destructo**: the levels are real landmarks. The level select is four tutorial levels (First Stones, Lookout, Garden Wall and Step Shrine), then 30 landmarks ordered by difficulty and region; the invented levels are out of the list. Eleven landmarks are new: Notre-Dame, the Pantheon, the Arc de Triomphe, Hagia Sophia, the Blue Mosque, a Japanese castle, a stacked pagoda-segment tower in Taipei, a skyscraper with a crown in New York, a television tower in Berlin, a sail-shaped hotel in Dubai and a bridge in San Francisco, all built of small bricks from openly licensed models (CREDITS names each model, its author and licence) and chosen by a check in which a judge shown only the frame must name each one. Mount Rushmore, Brooklyn Bridge, the Kremlin, the Brandenburg Gate, the Great Wall, Machu Picchu, Mont Saint-Michel, Neuschwanstein and a few more are built but held until they read at a glance.

## 0.18.0

- **Destructo**: a structure that loses its footing now falls over as one solid piece. Before, a tower shot in the foot mostly sank into itself and crumbled in place. A bonded structure is now one rigid body: when its supports go it is released as one body and gravity topples it, then it breaks into slabs and rubble where it lands. With half of the Eiffel Tower's footing out, two seconds later it has gone sideways 9.4 m and tipped 61 degrees; the Black Tower tips 44 degrees, the Empire 45, Pisa 19.
- **Destructo**: supports share the weight. Each leg, base column or shaft segment of a frame carries a share found from where the structure's weight sits over its supports and is good for 1.25 times that share; when one is destroyed its share moves to the rest and any support now over its limit crushes, until it is stable or the footing is gone. One shot at one leg of the Eiffel Tower crumbles the leg, and the tower leans toward it and goes over; a building with many columns absorbs the loss of one.
- **Destructo**: a blow's push on a standing mass is capped at the blow's own momentum (a 50 kg ball was shoving a 25 tonne tower several metres a second), so one shot no longer shoves a tower over or releases it by push. Liberty, the Sphinx, Iron Lady and Pisa have retuned ammunition, pars and marks.
- A check fires the launcher's own shot, heavy ball and charge at the foot of eight landmarks, and counts every tick in which something stands or sleeps with no path to the ground.
- Build: Lanternfall's world check runs as four parallel jobs, so a run takes about 12 minutes.
- Known: a charge at one leg topples the Eiffel Tower by four seconds, not two; the Needle and the Black Tower shot at one base column still fall; the Taj Mahal does not topple from a shot at its foot.

## 0.17.2

- **Destructo**: structures no longer hang in the air. Forcing a piece of rubble to sleep put its whole connected group to sleep, so a tower or a statue's torso could stay motionless with nothing under it; forced sleep now applies only to rubble lying within 0.7 m of the ground when fewer than 120 bodies are awake, and a frame released out of balance keeps a lean as it falls. A check fires the launcher's own shot, heavy ball and charge at the foot of eight landmarks and counts every tick in which something stands or sleeps with no path to the ground (the old rule fails it with 508 ticks).
- Known: a tower shot in the foot still mostly sinks into itself instead of toppling; the fix, a released mass falling as one rigid body, is next.

## 0.17.1

- **Destructo**: a level start never freezes the screen. While a level builds, the dimmed last view stays up with a spinner turning on the real clock, "Building <level>", a progress bar and a phase line, and Back cancels. The level's drawing is built a slice a frame behind the screen, the replay's second world is never waited for, and the first level builds under the engine's progress bar at start. A check records the frames of a start and fails if the spinner stops, the text goes, the progress goes back or a frame takes over 100 ms; the old blocking path fails it with frames of up to 28 seconds.

## 0.17.0

- **Destructo**: the game answers you at once. After a shot leaves, aim, ammunition and fire were shut until the rubble settled (2.7 seconds here, up to 15 on a big collapse) and presses in that time were thrown away. Now the aim opens when the shot strikes, the launcher turns and ammunition changes in the same tick, and a fire press made while the shot is in the air is kept and fires the moment the aim opens, with a "FIRE QUEUED" mark. The ammunition icon and the menu tile pop in the frame of the press.
- **Destructo**: the sticks aim properly. They had a dead zone so wide that a push of 0.3 did nothing and a push of 0.6 turned at 0.07 rad/s; now the dead zone is 0.12 with a smooth curve, a full push turns at 1.2 rad/s (it was 0.58), speed eases on and off, a held d-pad sweeps half a radian in 0.62 s, and a one-frame tap is under a tenth of a degree. The orbit is eased. The level select repeats a held direction (40 tiles a second where it was 4) and wraps. Free fire has 99 of every ammunition.
- **Destructo**: the barrel kicks back when it fires, and the winning blow runs the world at 0.35 speed for a third of a second, eased in and out, with input never held (no shake, no flash).

## 0.16.1

- **Destructo**: the tall landmarks are no longer a thin shell over a solid core. A tower is a perimeter wall, a floor
  slab every 3.6 m, a hollow shaft and columns; the Needle and the CN Tower have hollow tubes with landings; the
  pyramids' cores are made of normal bricks. When the footing goes a tower tips about the edge of what is left and
  pancakes into rubble within about three seconds; four seconds after half of the footing is broken, 83 to 99 percent
  of the blocks have moved more than a metre or are gone on every tall landmark (the Great Clock, Angkor Wat and the CN
  Tower included, which stood on their cores before). A tilting tower froze mid-fall because sleeping one piece of
  rubble put its whole connected group to sleep; it now sleeps only when fewer than 120 bodies are awake.
- Build: the native logic checks run as parallel jobs beside the carts job, and a tag skips them, so a release takes
  about a third of the time.

## 0.16.0

- **Destructo**: buildings no longer flop. Structures are rigid chunks held up by what is under them, with no weld
  joints, which had made everything above a broken leg hang together as one soft jointed chain. A chunk that loses its
  support falls as a solid piece and breaks apart where it lands hard: knock out one leg of the Eiffel Tower and the
  top tips over rigid, breaks into sections and shatters into a heap (the largest piece four seconds later is a few
  blocks, nothing rebounds). Each shot leaves at its own fixed power: a shot at 62 m/s, a heavy ball at 40, a charge
  lobbed at 28. A stone crack or a steel groan sounds when a chunk lets go, a thud, chips, dust and pad rumble follow
  when it lands, the charge's boom is delayed by distance, and the camera follows the collapse. The pars and marks were
  retuned for the fixed power.
- Known: the cores of the landmarks are still solid blocks inside their walls, which is why a tower's middle is too
  rigid and why some landmarks do not fall to a leg-out; real floors, columns and hollow cores are next.

## 0.15.1

- **Destructo**: the next level is ready the moment you accept it (50 to 130 ms; the Empire took over 15 seconds, Iron Lady over 5). It builds in the background while the results card shows, and the level-select preview builds in the background too; if you accept before it is done, the card says "Building the next level". The replay's second world builds in the background. The depth-fighting scan of the whole field is gone (the grass shares no planes), which was most of the load time. A level with nothing built ahead of it, such as the first after the title, still waits for its build.

## 0.15.0

- **Destructo**: simpler controls and a clear screen. Aim with the left stick or the d-pad, go round the structure with
  the right stick, South fires, West and East change the ammunition, North toggles the wide view, Start pauses. No
  triggers or shoulder buttons are read, and there is no charging: each ammunition leaves at its own fixed power (a shot
  and a heavy ball at full speed, a charge lobbed). Mouse and touch aim by drag and fire by tap.
- **Destructo**: the play screen shows only a share bar, the shots against par, the crystal count and the ammunition;
  the level name and par show at the top for three seconds; one hint at a time shows and goes once the control is used;
  the result card can be skipped at once; the level select is four columns of large tiles with stars or a padlock.
- Known: the computer player needs more shots than par on Tower Bridge (7 against 5) and Angkor Wat (6 against 3) now
  that the power is fixed; the pars are being retuned.

## 0.14.3

- **Destructo**: the level ends the instant the last crystal is down. The results card and the stars show at once
  (before, a level was judged up to 7 seconds after the last crystal fell, with "Settling..." on screen), and the
  rubble keeps falling behind the card. The share the card shows keeps growing while rubble falls (up to 8 seconds), so
  the stars stay fair.

## 0.14.2

- **Destructo**: the landmarks stand rigid. They had swayed and leaned for seconds as the game began (the welded
  towers' tops moved a quarter to half a metre) because the engine holds a weld with a soft constraint that sags
  under the weight above it. Every landmark now starts asleep, in its design pose, and settles by nothing; the six
  that never fell asleep (Empire State, Tower Bridge and the Statue of Liberty among them) rest at once and cost
  nothing until hit. The check's settle bound is 2 cm for every landmark, with a control that runs the old soft
  welds and must fail.
- Bricks that cling together after a hit and a tower that shatters as it falls are written up and built behind
  switches that are off for now, because turning them on breaks the par of several levels.

## 0.14.1

- **Towers**: the cursor's P1 to P4 label no longer covers a deploy button. The pills and the label are laid out from
  measured boxes, the label sits just above the top pill (under the bottom one near the top of the screen), and every
  HUD element registers its extent so a cursor slides to the nearest clear place: two cursors a couple of tiles apart,
  the top row of maps 8, 10, 17 and 22 under the wave line, the side columns of maps 7, 13, 20 and 25, and the map
  banners are all clear. A check sweeps every slot of all 30 maps at 1 to 4 seats and three screen sizes. A second
  layout with one face-button diamond at the cursor is built behind a switch and is not the default.
- **Towers**: a long session no longer runs out of memory by map 16 (a map's lightmap was never freed when the map
  changed).

## 0.14.0

- **Destructo**: famous buildings of the world as the first levels, nineteen of them (the Great Sphinx, the Pyramids of
  Giza, the Taj Mahal, the Parthenon, Tower Bridge, the Leaning Tower of Pisa, the Statue of Liberty, Angkor Wat,
  Chichen Itza, the Moai, Big Ben's tower, the Eiffel Tower, the Space Needle, the Empire State Building, Willis
  Tower, Burj Khalifa, the Sydney Opera House, Christ the Redeemer and the CN Tower, some under lightly changed names),
  each scaled to the field with its proportions kept and built of thousands of small bricks of stone, steel, glass and
  brick that break the way their material does; most come from openly licensed 3D models (CREDITS names each). Each
  level opens on the view that identifies the building, and a check asks a judge who sees only the frame to name it.
  Six more are built and held until they settle cleanly. The orbit camera (right stick, or hold East with the d-pad)
  aims round a structure. Every Destructo check now runs as a cart through romdev, including frame timing.
- **Destructo**: the city skyline no longer crashes a cart (the depth-fighting scan's grid is bounded by memory); the
  physics steps on at most 12 threads (faster on a busy machine); a pad counts as a seat's input in versus; the quarry
  is brighter; the explosion's scorch mark is named before it enters the scene, which the engine now needs.

## 0.13.2

(0.13.1 was tagged on a commit whose CI run was dropped, and 0.13.2's build failed on Destructo's scorch mark under
engine v0.46.2; 0.14.0 is the first release of this line that builds.)

- **Lanternfall**: the camera no longer whips a bright room in and out of view when the hero hops through a doorway
  (it had reached five flashes a second at the top of the screen); the view takes a new room after a moment and glides
  to it at most a screen in 0.6 s, and the far layers ease with it. The backdrop's trees stand on painted ground in
  every layer, with a grounding check across every level.
- **Launcher art**: the Lanternfall cover shows the lamplighter large beside a lit lamp, the Towers cover the crimson
  crowd on the volcano map, and Ember Throne's logo is bold in two lines. All art is now taken from the carts through
  romdev.
- **All games**: a photosensitivity sweep runs a busy stretch of every game on GL and WebGPU, with a strobe control that
  must fail.
- **Towers**: the snow maps (16 to 20) no longer crash the cart when they load (the depth-fighting scan's grid is now
  bounded by memory). Every map's ground and pools draw with their baked light on a cart; they had drawn unbaked
  because one maths function differed by a hair between the machine that bakes and the cart. The explosion's scorch
  image is in the pack. A timing check runs every map through romdev on GL and WebGPU with bounds per map.
- Engine v0.46.2: physics uses at most 12 worker threads by default, decal images load when they are assigned, and the
  photosensitivity check runs through romdev.

## 0.13.0

- **All games**: each cover carries the game's name across the top, large enough to read at a launcher's grid size,
  and each cart's manifest names its title (Destructo, Ember Throne, Jewels, Lanternfall, Pinball, Skate, Towers).
- **Launcher art**: Destructo, Ember Throne, Jewels, Lanternfall, Pinball and Skate are taken again from the games as
  they are now. Jewels and Skate have bolder logos.
- Engine v0.45.0: the shell's menus take touch and mouse, a load without a seed asks for no extra draw states, and
  split screen's fog holds.

## 0.12.0

- **All 3D games**: no surface fights another for the depth test. Faces laid flush on others (props' parts, the rock's
  folds, signs and sidewalks, the pinball table's walls and cabinet, the buildings' trims) are layered apart when the
  game builds, so the speckle where they met is gone; surfaces that look the same where they overlap are left alone.
  A depth-fighting check runs in CI.
- **Characters**: athletic proportions across the cast, measured by a new check against an athletic adult (heads,
  shoulders over waist, limb taper, hands and feet at a real size):
  - **skate**: the four riders, with closer-fitting tees, sleeves and trouser legs.
  - **Ember Throne**: the cast's arms at full length and their sleeves and breeches tapered. The brute and the two
    bosses carry their size in the chest, back and shoulders.
  - **towers**: the ghoul, imp, shade and ogre rebuilt, with the ogre a muscular brute. Walkers keep a foot on the
    ground in every frame. The desert's crowd flags take the pale edge the snowfields have.
  - **Lanternfall**: the lamplighter, the knight and the Brass Sentinel; the statues are now carved figures.
- **skate**: the board is a street deck in its real proportions: a thinner deck with gentler kicks, low dark trucks,
  smaller matte wheels and open space under it. A check measures it from the game camera against a real board.
- **towers**: creeps and towers draw their upper faces first, so the scene costs less on GL and WebGPU with the same
  picture.
- Engine v0.39.2: GL's depth prepass writes depth only (Ember Throne's meadow costs less on GL), and romdev test runs
  wait as long as their frames take.

## 0.11.0

- **towers**: the difficulty is tuned for a first-time player. A boss is a lesson on the first maps and grows to its
  full strength by map 18; a wave's creeps are shared over the gates by the length of each road, so a gate beside the
  core no longer sends half the wave; the next-wave line names a kind the map has not sent before, with what it does
  and the tower that answers it. Maps 1 to 7 are held by a newcomer alone or in two, the later maps still challenge,
  and maps 11 to 30 are retuned so that skilled players lose some of the core again. A newcomer check plays the maps
  the way a first-time player does, from what the screen shows and at a person's pace.
- **towers**: a late crowd reads as figures, not a carpet: each creep has its own size and shade and is drawn a little
  apart from those it overlaps, and ogres and bloaters carry a rim of their own colour inside their outline, at no GPU
  cost. The crowd check judges the volcano's ogre wave.
- **towers**: lightning swells in and fades instead of cracking: the coils' strikes and the storm's, with their light,
  so the volcano stays at two flashes a second at most in any part of the screen (WCAG allows three). A strike is never
  cut off for a new one.
- **skate**: riders can ride goofy (right foot forward): a STANCE row on the setup for the first player, up or down on
  the stick for the others, saved with the skater. Every trick has its goofy twin. The bots ride both stances.
- **skate**: a landing missed by a little at a pace that can be run off is a run-out: the rider steps off, runs after the
  rolling board and steps back on, instead of falling. A run-out check holds it.
- **pinball**: the mirror ball reflects as sharply as in 0.10.0 on the new engine.
- Engine v0.39.0 (through v0.38.9): no screen shake anywhere (none of these games used it: hits are felt in the pads).
  The pinball and Ember Throne perf gates bound each window's mean frame time.

## 0.10.0

- **Ember Throne**, the combat round: a blow that lands holds both fighters still for a few ticks, knocks the foe back
  by its weight, and turns toward a foe locked on or just in front. Shields block blows from the front, and a heavy
  blow knocks them aside. Foes have poise that breaks into a stagger, open for a critical; after a big blow they are
  spent for a moment. Foes circle to the player's flank instead of lining up, bosses chain blows in their later phases,
  and lurkers wait half risen in the marsh pools until the player comes near. A flask refills after a fight is won.
  The pad rumbles on landed blows, hurts and kills; no screen shake.
- **Ember Throne**: the camera no longer stops inside pine and fir needles. The canyon, keep, heights, marsh and
  meadow are relit (exposure, sky fill, mist, a blue morning haze over the meadow's far hills). The shield bearer's
  shield is a plank that falls with its bearer.
- **Ember Throne**: the look check judges each region on five frames across the journey instead of one.
- CI: the carts job may run for 90 minutes.

## 0.9.0

- **Lanternfall**, the combat round: a blow that lands holds the world still for a few ticks (longer for a kill or a
  blow taken) and knocks the enemy back by its weight, a downward strike restores the dash, and the pad rumbles on
  blows, kills, hurts, plunges and wardens. Four new enemies, each with one idea: the puff (only a blow from above
  hurts it, and it bounces you), the dropper (falls on whoever passes under), the burrower (a ripple that follows you
  along the floor, then bursts up) and the eye (charges a beam along its row). Each region has its own cast, and
  creatures struck down stay down until a rest. Relics give charms in the order found (longer reach, a cutting dash,
  a sprint, energy from kills, a faster mend, a higher pogo, a thorn ward, quicker strikes, a twin spark, a wider
  plunge, a second wind). Item rooms lock as trials with two waves of guardians first. Wardens stagger at half health
  and come back with a second phase. A fall leaves your lantern's flame where you fell, holding some energy to take
  back. A dash can leave straight off a wall you cling to.
- **Lanternfall**, the world round: hand-shaped set pieces among the rooms, a new order of abilities (the grapple line
  third, climbing after the Brass Sentinel, the plunge in the Forge), 13 shrines, grapple shortcuts in four early
  regions, cracked caches in plain sight, and keepsakes to find past the last charm. The map marks finds seen but not
  yet reached, map stones, landmarks, region names and the gates by the ability each wants; map stones and tablets
  show cards. Each warden's arena is laid out for it, and the opening room leads along its floor with lamps showing
  the way.
- **Lanternfall**, the painted look: every creature is painted in code with shaded forms, fur, chitin, scales and
  glowing eyes, with a rim of light on top. The rock carries painted features (boulders, cracks, strata, fossils,
  roots, crystals, ore, gears, shells, moss), each region has its own rock, values and accent, and every ledge in the
  air hangs on chains or brackets or stands on posts. Painted props fill the rooms (lamplighter statues, garden
  trees, crystal clusters, machines, shelves of books, mushrooms, ferns, grass and flowers that sway in the wind),
  trees with bark and leaves stand in the background, arches carry masonry and ivy, and landmarks and tablets are
  painted from the world's own props. The strike sweeps as a soft ribbon behind the lantern and the dash as a smear.
  Nothing strobes: hits and hurts swell and fade.
- **Ember Throne**: a new cast. All eight figures are rebuilt from CC0 base characters and fantasy outfits with
  generated plate, helmets, crowns, horns, robes, coats, capes and masks, larger heads and hands, and baked skin.
  Every figure has a rim light, foes' outfits are tinted by region, each figure picks its level of detail from its
  size on screen, and feet are planted at each kind's ankle height.
- **Destructo**: a level is judged once its world has gone still, never while the structure is still falling. Stars:
  one for every crystal down, two within par, three within par with the structure brought down to its mark, and the
  HUD shows the share down live. The last shot can be watched again as an instant replay that follows the shot and
  turns slowly round the impact in slow motion. Free fire on the select screen (every structure, endless ammunition,
  never judged), a party mode with steady hands, and powder kegs that set each other off. Grass, the sea drawn as
  water, a dust plume that drifts downwind over a collapse, a mark on the ground where the structure came down, raw
  insides on broken pieces and ambient occlusion from Medium up. Every light swells and fades instead of flashing.
  A cannonball now strikes with a burst that crushes and drives back the blocks around it, so every level can be
  cleared with ordinary aim; the aim path runs all the way to the structure's face, and par is retuned to a steady player's
  shots. In co-op any pad plays any turn, and in versus and party any pad can play a seat left idle for eight seconds of
  its turn. A new check has eight simulated players, aiming from what the screen shows with a person's aim error and
  reaction time, clear every level with its ammunition.
- **jewels**: bigger clears. Every cleared stone gives off light, and the stones around it are lit by it; the velvet
  keeps a soft afterglow where a clear was. Clears throw shards, dust, rays and a shockwave, and the room warms as a
  cascade escalates, ending in a sweep at its climax. Fixed: the emerald cut's flat top no longer fills white when
  one lamp lines up with it, and the finale's word sits in the panel instead of a band over the board.
- **skate**: the riders move like skaters. Feet stand where skaters put them on the deck, the push drives the back
  foot past the tail, carves lean as far as the turn asks, transitions load the legs, the ollie snaps the tail and
  drags the front foot up the grip, flips flick off the nose while both feet lift, grabs pull the board up to the
  hand, grinds and manuals sit over their truck, and a bail braces before the ragdoll takes over.
- **towers**: nothing strobes: lightning is one fork that writhes and fades, flash lights, beams, coils and mortars
  swell in and fade out, hit creeps warm and cool, and the core count glows instead of blinking. The third level
  comes in two branches (arc, blizzard, prism and napalm on the second). Towers help each other: blasts shatter frozen
  creeps, beams heat faster on slowed ones, lightning leaps farther off chilled ones. Each player has a storm to call
  during a wave. Killed creeps tip over and sink with a coin rising, each wave's banner says what each player did,
  tower levels show at a glance (halos and a crown), crowds stay readable against any ground, and cloud shadows drift
  over the map.
- **pinball**: nothing strobes: every light eases to what the rules want, pulsing lamps are slow smooth waves,
  flashers rise, hold and fade and wait 1.3 s before firing again, a spinning spinner is drawn turning slowly, and the
  dot display slides and brightens instead of blinking. Each table has its own modes, toy and wizard mode (Coral
  Deep's creature, Star Foundry's magnet and forge ring, Neon Fair's high striker), with roving shots, hurry-ups,
  target sweeps and two-ball modes, and five goals a table beyond the score, kept as stars. A painted backbox per
  table, illustrated playfields, and the machine standing in a dim arcade room between the other two tables. The pad
  rumbles for flips, coils, drains and jackpots. A ball that stops on a ramp's crest now rolls back instead of
  balancing there for ever.
- Engine v0.38.8: Lanternfall's flipped and turned painted parts are lit the way they face (the engine turns a 2D
  sprite's normals with its rotation and flip), so each part is painted once instead of once per facing. Every game's
  flash check now uses the engine's flash analyser (WCAG 2.3.1 and the Harding test's thresholds) with a strobe
  control that must fail.

## 0.8.2

- pinball: the flippers answer much faster: they move on the simulation step of the press, reach full stroke in
  about 24 ms and drop back in 28 ms, and the ball is drawn on the same step as the flippers instead of one behind.
  The flippers stay live until a tilt, through the drain and the bonus count, so a ball that has slipped past them
  can still be saved. The face buttons flip (west and east) and the south button flips both once the ball is in
  play; the prompts show them.
- jewels: a second look round. Each stone is cut and coloured against real gems (ruby with dark quarters and cross
  flashes, golden citrine, royal sapphire), glints come only from real highlights and twinkle as the stones turn,
  the tray is tufted velvet with a soft dish under each stone and the light each stone throws pooled in its shadow,
  and the frame is lacquered walnut with gold inlay. It also draws faster.

## 0.8.1

- Engine v0.38.3. Every cart now carries its real version in its manifest: a release cart says this release's
  number, any other build says the last release plus a development mark. A tagged release builds its own carts and
  checks every cart's version against the tag before publishing.
- Ember Throne's terrain draws its second paint layer more cheaply (from the engine), and sun shadows skip their
  lookups where no shadow cascade reaches.

## 0.8.0

- **jewels** (working title): a calm, untimed match-three for one player, readable from across a room, played with a
  pad, touch or a mouse. Nothing on the board moves unless the player moves it: an illegal swap springs back for
  free, the hint is free and unlimited, and a deadlocked board reshuffles itself. The stones are cut gems traced per
  pixel through their real facets (round brilliant, emerald cut, princess, pear, marquise and trillion), with Fresnel
  reflection at every face, total internal reflection, colour that deepens with the stone's thickness, fire from
  dispersion and the light they cast onto the velvet tray. Clears burst bigger with more stones, and cascades build
  with each step.
- skate: the bots skate from line to line through the parks instead of stepping back to a start, vert airs leave at
  the ramp face's angle, the plaza has more contrast, the sunset sky no longer bands, and the camera swings back
  behind the rider after a vert landing.

## 0.7.0

- **Ember Throne**: a third-person action adventure for one player, with a drop-in second. The wanderer gathers the
  Sun Key and the Moon Key to open the Ember Keep and face the Ember King on his throne. One connected world of eight
  regions (a ruined hollow, an amber canyon, a marsh with a temple, a glowcap wood of giant mushrooms, frozen heights
  over a gorge, a lantern-lit underway, a windward spire and the keep), with switchbacks, a cliff path over a timber
  bridge and doors that open back as shortcuts. Lock-on sword fights with a roll, stamina and a healing flask, a maul
  that breaks cracked stone, three bosses with phases, shrines that save. Feet stay planted on slopes and stairs, the
  camera keeps out of walls and foliage, and every prop is checked to stand on the ground. Known open item: the
  meadow runs over its speed target on the reference laptop GPU and is being worked on.
- explorer is now **Lanternfall**: the game, its carts (lanternfall.wasc), apps, tests and launcher art carry the new
  name. Holes through floors now read as drops into dusk and mist with roots, icicles or chains hanging over them;
  the undersides of overhangs are shaped instead of stepped; each of the 13 regions has its own rock (sandstone,
  slate, basalt columns, ore veins, crystal, coral, cloudstone and more). It also runs faster (3.0 ms on GL and 3.2 ms
  on WebGPU on the reference laptop GPU, from 3.4 and 3.8). Saved games from the earlier name do not carry over.
- towers: pools are real water with irregular shorelines, deep colour, drifting sky glints and wet banks; lava pools
  have a cracked crust with heat shimmer; rock outcrops are faceted cliffs with strata, boulders at the foot and moss,
  sand, snow or ash on top. Two players' cursor labels no longer overlap.

## 0.6.0

- demolition is now **Destructo**: the game, its carts (destructo.wasc), apps, tests and launcher art carry the
  new name.
- Destructo gets a new look: towers of warm stone, timber and plaster under slate, terracotta and copper roofs, and
  the tall towers carry stepped roofs too, so the roofs and finials show from the launcher. Trees of layered foliage
  (oaks, birches, spruces, snow-laden firs, date palms, two species a setting) sway in the wind; the ground rolls past
  the field of play and the yard and track are worn into it. The desert is pale dunes under red mesas instead of an
  orange haze, and the snow is shaded. The look check passes on all seven settings, the biggest collapse stays under
  4 ms on GL and WebGPU and the biggest blast inside one 60 Hz frame.

## 0.5.0

- **demolition** (working title): a physics destruction game for one to four players taking turns, in co-op or
  versus. Towers, walls, bridges, castles, scaffolds, stepped pyramids and keeps of wood, stone, glass and steel,
  from 44 to about 2500 blocks, stand in settings of their own (highlands, a meadow, a river gorge, sea cliffs, a
  quarry, desert mesas, a snowy pass). A launcher fires shot, heavy balls and charges at glowing crystals hidden
  inside; blocks wear down and break into pieces, dust and shards, and whole structures come down on the engine's
  3D physics. 30 levels, each checked to stand still for a minute, float nothing and fall to the bot within par.
  The biggest blast stays inside one 60 Hz frame (the effects are prepared at load and breaks are spread over a
  few ticks).

## 0.4.0

- towers gets a new look: paths are smooth curved roads of real materials per theme (packed earth with a brick
  curb, slate cobbles, sandstone flags, frozen gravel, ash crust, pale flagstones) with a clear step from the
  ground, wide stretches become paved plazas, rock outcrops are shaded stone, pools have shorelines and lava a
  cooling crust, and each tower type has its own colour again (bolt violet, frost ice-cyan, beam rose, mortar
  amber) with the owner's colour on its trim. Creeps walk only the drawn road, a creep stuck for 6 seconds is
  moved on, and maps 11 to 30 are retuned for the new layouts. A look check measures each
  theme's contrast and fails stair-stepped edges.

## 0.3.1

- skate looks better: thinner, bluer haze so every horizon keeps its colour; cars with real shapes and glass
  cabins, trees of layered foliage, sunlit cumulus clouds, building fronts with sills and piers; the street plaza
  gets planters with trees, granite bands, benches and longer morning shadows; a colour grade per park. Its
  four-way split runs faster on WebGPU (3.6 ms, was 4.1 ms), and the Big Sky practice rail moved clear of the
  giant quarter pipe.

## 0.3.0

- **explorer** (working title): a 2D exploration platformer for one player with a drop-in second. One
  underground world of 13 regions and 356 rooms; seven abilities (a second jump, a dash, a wall climb, a plunge,
  swimming, a grapple and a spark) each open ways that were shut. Six wardens, shrines that save and carry you
  between them, and a map that fills in as you explore. Drawn with the engine's 2D renderer: lit sprites, soft
  shadows, bounced light, light shafts, bloom and a colour grade per region. CI checks that the world can be
  finished in ability order with no dead ends, every pickup reached and nothing floating, and that the jump's
  feel stays in its bounds; a bot plays it through to the end.

## 0.2.0

- **skate** (working title): skateboarding for one to four players in split screen, in five original parks,
  each with its own setting to the horizon and its own time of day, lightmapped. Flips, grabs, spins, grinds and
  manuals with balance meters link into combos; a bail loses the combo and drops the rider as a ragdoll. Free
  skate, a two-minute score attack with goals and a saved high score per park, and score battles. The board runs
  on the game's own controller, substepped and swept against the park's triangles; every park is checked in CI
  (nothing floats, the bakes are current, a bot skates every line).

## 0.1.1

- Engine v0.38.0 (its 2D rendering releases v0.37.0 and v0.38.0: tiled 2D lights, soft shadows, a high-range
  2D post chain, 2D bounced light, water, GPU particles, sprite instances, colour grading). towers and pinball
  draw the same as before.

## 0.1.0

The first release: two games on engine v0.34.3, each as one dual GL + WebGPU cart.

- **towers** (working title): a tower defense game for one to four players on one screen. Each player builds
  in their own share of the map; the four towers (chain lightning, frost, a ramping beam, a mortar) build from
  a diamond of the face buttons round the cursor and upgrade to level 3. Waves of eight creep kinds grow into
  the thousands on the crowd system, with a boss every tenth wave. 30 maps in six themes (meadow, autumn,
  desert, snow, volcano, crystal) with six path layouts, merging gates, rock and pools, each baked and checked
  in CI: the path, the pads, fair shares, grounding, the bake and a two-bot clear.
- **pinball** (working title): three original tables (Coral Deep, Star Foundry, Neon Fair) with ramps, pop
  bumpers, drop targets, four modes each and a three-ball multiball, for one to four players taking turns.
  The ball runs on the game's own solver, swept and substepped so it never passes through a wall or a flipper
  at any speed. A dot display, a chrome ball with reflections, lit inserts and flashers, nudge and tilt, and a
  saved top five per table.
