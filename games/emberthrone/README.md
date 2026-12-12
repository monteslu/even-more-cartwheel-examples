# Ember Throne

A third-person action adventure through one connected world, for one player, with a second able to drop in at any
time. The wanderer gathers the Sun Key and the Moon Key to open the Ember Keep and face the Ember King on his throne. `games/emberthrone/`.

## The story

The journey is told as it is played, from the first new game on, in voiced lines with subtitles: 73 lines, made
ahead of time with the Kokoro-82M voice model and played on the engine's speech bus.

- A guide meets the wanderer in the Green Hollow, and comes back with a word when you fall.
- Each warden speaks an intro, calls out in the fight (a new phase, spent, winning, losing), and is framed by the
  director's shots at the finisher. Over each beaten warden you choose: spare or kill. A spared warden can be called
  into the Ember King's fight.
- A keeper at every shrine has once-only lines, keyed to how often you fell to the warden near it.
- The King has an intro and a defeat, and a choice before the end decides which of two endings you see.
- The speaking figures move their lips and show what they feel.

Hold the skip button to pass a scene; its choices keep their defaults. Voices and Subtitles are rows in the settings.
The journey is kept in the save each time you rest at a shrine. Boss trials, each warden and the King on their own,
are in the pause menu.

## The world

Eight regions on one 640 m terrain, joined so that the way back is often a shortcut:

- **The Green Hollow**, a meadow with a ruined village and the first shrine. Stairs climb north to the canyon; the
  keep's gate stands to the west (it wants two keys); a door to the east only opens from the marsh side.
- **The Amber Canyon**, sandstone under violet cliffs. A terrace holds the Stonebreaker, a maul that breaks cracked
  stone; a ledge holds a heart vessel; a ring of pillars at the top of the north stairs holds the Thornwarden. A
  cracked wall closes the passage east.
- **The Tidemarsh**, teal pools and stilt trees, slow to wade. A stamina charm waits on an island; the Tidecaller holds
  the marble temple at the south end; a lever opens the door back to the hollow.
- **The Ember Keep**, a red keep on an ember hill: a courtyard with a shrine, a long walled ramp, and the Ember King
  on the throne top.
- **The Frostspine Heights** lie above the switchbacks east of the marsh. Follow the bell towers across the snow
  to a chest containing a heart. The cliff path leads west over a timber bridge and down to the Thornwarden's
  ring. A second heart waits at the end of the gorge below the bridge.
- **The Underway**, a vaulted road under the hollow's south hills. Blue light falls through iron grates onto brass compass roses between the braziers.
- **The Windward Spire**, a stone tower above the open downs. A path climbs from the Underway’s twin pinnacles to a roadside shrine. A spiral stair leads to a chest at the summit.
- **The Glowcap Wood**, a deep wood of giant glowing mushrooms east of the marsh, with a second stamina charm.

Things to find: seven heart vessels (five in the world, one from each of the first two bosses), two stamina charms, the
Stonebreaker, the Sun Key and the Moon Key. Shrines heal you, refill the flask, bring the foes back and save; a fall
wakes you at the last one you rested at.

## Controls

The screens show each control with the engine's button prompts for the device in hand.

| Action | Does |
|---|---|
| move | the left stick or the d-pad; the camera follows by itself (the right stick turns it) |
| attack | a light cut; press again for the second and third of the combo (the maul: an overhead) |
| heavy | a spinning cut that knocks foes down (the maul: a ground slam) |
| dodge | a roll the way you move, invulnerable through most of it; with no direction, a back step |
| lock | lock on to the foe in view: you face it, the camera keeps you both in view; flick the right stick for the next one |
| use | rest at a shrine, open a chest, pull a lever, unlock the gate; with nothing near, change weapon |
| tonic | drink from the flask |
| swap | change weapon |

Every action costs stamina; it comes back when you stop spending it. A blow that lands stops the world for a moment
and is felt in the pad; break a foe's poise and your next blow is a critical. Foes come at you two at a time while the
rest circle round behind you; every blow has a wind-up (a flare of light on the foe), and area blows a ring on the
ground. Shield bearers turn cuts from the front (go round them, or break the shield with a heavy), slingers throw at
whoever stands still, and something waits under the marsh pools. Beat a whole group and the flask gets a sip back.
Bosses change in their later phases: charges, strings of blows, and shockwaves that run out along the ground (roll
through them); after their biggest blows they stand spent for a moment, open to you.

## Builds and tools

| | |
|---|---|
| `emberthrone` | the game |
| `emberthrone_auto` | the bot plays the whole game through the controls (hosts that send no input, the gates, the soak) |
| `emberthrone_bench` | the perf gate's scene: the bot in the Tidecaller's fight |
| `tools/chars/build-real-cast.sh` | the characters: realistic figures from MakeHuman's CC0 assets through MPFB 2 in headless Blender (`tools/chars/blender/real_cast.py`: bodies, skins, faces with ARKit morph targets, hair, clothes, generated leather and plate, PBR atlases from ambientCG's CC0 materials), then written on the full skeleton (`tools/chars/make-real-cast.mjs`); `tools/chars/fetch-real.sh` installs MPFB and fetches the assets |
| `tools/chars/build-cast.sh` | the earlier cast: CC0 bases dressed and recoloured in headless Blender, written on the full source skeleton (`tools/chars/make-characters.mjs`) |
| `tools/chars/fetch-anims.sh` | the motion: the CC0 Universal Animation Library 1 and 2 fetched and checked, the game's clips picked, joined, timed and filled in (`tools/chars/blender/build_anims.py`) into `assets/anim/ual.glb`, which the packer retargets onto each figure (`assets/models/*.glb.cwimport`) |
| `tools/capture-chars.sh` | close-ups of the cast at the game camera's distance and at a portrait's |
| `tools/look-chars.mjs` | the same close-ups on romdev (GL and WebGPU), with frame bursts and the draw states the program table lacks |
| `tools/look-talk.mjs` | a story scene played on romdev, the director's shots through it, and the speaking faces' jaw (tale.jaw_max, tale.mouth_ok) |
| `tools/make-ground.mjs` | the terrain's eight ground layers, painted in the world kit's hand-painted style (soft patches, brush strokes, rock facets in shadow between the cliffs' rocks, paving stones) and checked to tile |
| `tools/make-glowcap.mjs` | generates the curved mushroom stems, luminous gills, spotted caps and distance meshes for Glowcap Wood |
| `tools/make-stylized.mjs` | the world kit from the CC0 Quaternius packs (see CREDITS): the trees, boulders and cliff pieces (cliffs.glb: grey and desert stone), the foliage the terrain scatters and the reeds, the pebbles, the village props, the raiders' axe, the village building pieces (village.glb: walls, a windowed wall, a roof, a gable), and the buildings' six painted materials (stone, the keep's brick, the temple's ashlar, flagstones, planks, roof tiles) |
| `tools/make-world-assets.mjs` | the iron and metal textures, props (the maul with its forged head), the other regions' old trees (leaf cards), the painted cloud layer and the contrast grade |
| `tools/make-flame.mjs` | the braziers' flame flipbook (8 x 8 frames: one tongue of fire over its life) |
| `tools/bake-coplanar.mjs` | what laying the faces that share a plane apart does to the world (`assets/world/coplanar.bin`, put back at load in place of a search of 15 seconds); run it after anything that changes the meshes of the world (`tests/emberthrone-load.mjs` fails until then) |
| `tools/survey.sh` | the program table from software GL runs (off the shared GPU) |
| `tools/swshot.sh` | a screenshot on software GL |
| `tools/capture-look.sh` | five play frames from each region spread over its fight, for the look check (`LOOK_REGIONS` takes some regions) |
| `tools/look-areas.mjs` | the world from the gameplay camera in each area (meadow, canyon, marsh, keep, spire, throne, the ramp) from one cart on romdev, GL and WebGPU, with the cart's wasm memory, for before and after looks |

Tests: `node tests/emberthrone-rules.mjs` (the combat feel on the real rules, each rule with a control that must fail),
`node tests/emberthrone-flash.mjs` (the journey and a boss fight every frame against the photosensitive flash thresholds, with
strobing controls that must fail), `node tests/emberthrone-soak.mjs` (the whole game on software GL, with a control that must fail),
`node tests/emberthrone-grounding.mjs` (no floating props, with a control that must fail),
`node tests/emberthrone-ground-shots.mjs out/ground` then `node tests/emberthrone-ground.mjs out/ground` (no seams and no
repeat in any region's ground, from the game's camera on romdev, and every layer tiles; with `--control` frames and
`--control-textures` the old ground must fail),
`node tests/emberthrone-grass-walk.mjs [cart dir] [--gpu gl|webgpu]` (the hero walks into the meadow on a pad: the
grass's flicker over the ground's own, held to the 0.51.0 grass's, with a hard-cut grass as a control that must fail),
`node tests/emberthrone-hair.mjs run <cart dir> <out dir>` then `measure <out dir>` (the hair, the beards and the
coats on their springs through a pad script: they swing and settle, never shake at rest and stay out of the body,
with the old rig, no collisions, slack chains and unlinked garments as controls that must fail),
`node tests/emberthrone-perf.mjs` (1080p High on the 890M, GL and WebGPU), `node tests/emberthrone-look.mjs out/look` (each
region mid-key, with real contrast and more than one hue family, with a control that must fail), and the gates in
`tests/emberthrone-gates.json`.

For a lighting pass on the dual-renderer cart, run `node tests/emberthrone-regions.mjs gl` and repeat with
`webgpu`. Each run keeps one Romdev session open across the eight regions and saves five 1080p High frames
per region in `out/emberthrone-regions/<gpu>`. The same colour and contrast checks apply to these frames and
the native captures. Check moving shadows separately with `node tests/emberthrone-ascent.mjs gl orchard`
and repeat with `webgpu`. Bright gravel between tufts of grass can flash during a run even when all five
still frames pass.
