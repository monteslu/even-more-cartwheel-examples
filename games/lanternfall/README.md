# Lanternfall

A 2D exploration platformer on cartwheel: the lanterns of the old city have gone out, and the hooded lamplighter
wakes its beacons again across one great underground city of thirteen regions, where every ability you
find opens a way you could not take before. Six wardens with two phases each, nine kinds of creature, trials that lock an upgrade's room, relics that each
give a charm, rooms shaped by hand in every region (a landmark to steer by, rewards in plain sight that a later
ability reaches, challenges, ambushes), hidden alcoves with the old city's story, shrines to rest at and travel
between, and a map that fills in as you go and marks what you have seen but not yet reached. A second player can drop in on a pad. `DESIGN.md` has the design.

## How the scene is drawn

The distant beacons move slowly behind the three painted layers in `src/art_par.h`. Their copper rings, stair-stepped roofs and mill gears give the skyline a recognizable shape as the player moves between rooms. `src/view.c` draws the shafts as strips of triangles that widen and fade toward the floor. They use the existing sky layer.

`src/art.c` makes each ledge from a color texture and a height field. The brass rivets, timber grain and ice facets react to the light while the top edge stays level with the collision surface. `src/creatures.c` positions the boots, bends the knees to reach them and draws the robe, scarf and lantern around that pose.

Run `games/lanternfall/tools/make-art.sh` with the project GPU suite lock after building the carts. The capture waits 120 frames before sending the room command so the world can finish loading.

## Controls

| | pad |
|---|---|
| move, aim | d-pad or left stick |
| jump | south |
| strike | west |
| dash (down + dash in the air: plunge) | east |
| spark (down + spark on the ground: mend) | north |
| grapple line | shoulders |
| map | Back |
| rest at a shrine | up beside it |

The game binds no keys: every wasmcart host maps the keyboard to pad 0, so a keyboard plays as that pad.

## Apps

| app | |
|---|---|
| `lanternfall` | the game |
| `lanternfall_auto` | the bot plays it along the checker's route |
| `lanternfall_bench` | the perf gate's scene: a warden fight, both players |
| `lanternfall_worldgen` | builds `assets/world.bin` (native) |
| `lanternfall_check` | proves the world and writes `assets/route.bin` (native) |
| `lanternfall_feel` | measures the movement (native) |
| `lanternfall_rules` | measures the combat rules (native) |
| `lanternfall_soak` | the rules and the bot, no window, no GPU (native) |

## Tests

```sh
TARGETS=native scripts/build.sh lanternfall_worldgen lanternfall_check lanternfall_feel lanternfall_rules lanternfall_soak
node tests/lanternfall-world.mjs     # the world is current and proven (rewards seen before reached, shortcuts, set pieces, no blind drops); nine broken worlds must each fail
node tests/lanternfall-feel.mjs      # jump heights, coyote time, jump buffer, the dash off a wall, the sprint, with controls
node tests/lanternfall-rules.mjs     # the hold after a blow, knockback, trials, warden phases, charms, with controls
node tests/lanternfall-soak.mjs      # the bot clears the game (every pickup, every warden), one player and two, two runs each; a NaN must be caught
node tests/lanternfall-flash.mjs     # a warden fight, every frame, through the engine's flash check (WCAG 2.3.1); a 5 Hz blink and an 8 Hz strobe must fail
node tests/lanternfall-look.mjs      # frames of eight regions: value, contrast, a complementary accent; a flattened grade must fail
node tests/lanternfall-creatures.mjs # every creature painted with colour and fine detail at game scale; the old flat shapes must fail
node tests/lanternfall-grounding.mjs [--hosts native,romdev] [--gpu gl|webgpu]  # no painted tree, spire, pier or stack of the backdrop floats: each foot on its ground in the texture and under it in the frames of every region; a trunk lifted 12 px must fail
node tests/lanternfall-flashes.mjs   # every creature struck fast, the heroes hurt: the engine's flash check, again on regions a 24th of the screen; hit flashes must fail
node tests/gate.mjs --gates-file lanternfall-gates.json   # GL and WebGPU, frames and state across hosts
node tests/lanternfall-perf.mjs      # 1080p High on the test GPU
```

Rebuilding the world: `build/native/project/games/lanternfall/lanternfall_worldgen games/lanternfall/assets/world.bin`, then
`build/native/project/games/lanternfall/lanternfall_check games/lanternfall/assets/world.bin --route games/lanternfall/assets/route.bin`
(in a build against the published SDK the tools sit in `build/native/games/lanternfall/`).
