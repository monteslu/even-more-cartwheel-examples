# Erosion

A port of mrdoob's "Erosion" (Codevember 2026 / 19, MIT; see CREDITS), extended into a game. A polished steel ball
rolled against the clock round slot canyons of cross-bedded sandstone: each course a loop of canyon grown from a
seed of ours by his code, worn by his floods, lit by his bounce light, in his sandstone, sand and stones, under his
sky, through his camera's response, with his sand streams, the ball's groove and dust, and his sound. The title plays his walk round the course.

| Control | Pad |
|---|---|
| Roll the ball (relative to the camera) | left stick or d-pad |
| Turn the view | right stick or the shoulders |
| Brake (and roll again from the finish) | south |
| Back to the last checkpoint | north |
| Back to the start line | back |
| Pause | start |

A run: from the start line all the way round the loop to it again, through the checkpoints (the pale lines across
the slot) in turn, against the clock; the best time a course is kept.

Each course lays its own ground in the canyon's sand (tools/erosion/course-ground.mjs), and the walls, the floods'
wear, the bounce light and the stones all meet it:

- **Ups and downs**: the floor rises over sand bars and terraces up to two metres and dips into hollows; the tight
  bends are banked against their outer walls; the steepest climbs (Copper Narrows, Saltlight Gorge) take a run at
  them, as the stick alone cannot push the ball up much past 35 degrees.
- **Jumps**: kickers, a ramp up to a lip the ball leaves the ground from and a slip face it lands on beyond. The
  flight is the ball's own: it leaves the ground wherever the ground falls away faster than it would fall, and a
  landing keeps its speed along the ground and loses what goes into it (a thud through the pad).
- **Pitfalls**: sinkholes in the floor and trenches across it, each with a clear way past (a side of the slot with
  room, a ledge along one wall) and, for a trench, a kicker that clears it. A ball that falls in is taken back to
  the last checkpoint: the picture dims for half a second and comes back there, the clock running on.
- **Hazards**: rockfall (a stone's shadow swells darker on the sand for a second, where the ball is heading, before
  the stone falls; it knocks the ball aside and bursts into dust) and quicksand (dark, wet, rippled sand that holds
  the ball to a crawl).
- **Speed-ups**: chutes, channels the floods polished down a descent (the pale rock with its scallops pointing the
  way), which take the ball faster than the stick can.

Ember Slot has each of these once, wide and plain; Copper Narrows has more of each, closer together, a climb that
needs a run at it and a trench with a ledge or a jump; Saltlight Gorge the most, with narrow ledges, rockfall in
runs and quicksand in pairs.

The canyon assets in assets/ are made by the tools in tools/erosion and kept in the repository: to make them
again, `npm install --prefix games/erosion/tools/erosion`, then
`node games/erosion/tools/erosion/build-course.mjs 303 808 777` (the courses, about five minutes each),
`build-canyon.mjs` (his own canyon, for the port's look checks) and `build-sky.mjs`. Each is packed
(tools/erosion/pack-canyon.mjs: quantized, meshoptimizer-coded). Frames: `node tests/erosion-port.mjs` (romdev).
The courses' features, each measured in the game's own sim with a control that must fail: `node tests/erosion-fun.mjs`
(romdev, GL and WebGPU); frames of each as a player meets it: `node tests/erosion-fun-look.mjs out/dir`.
GPU time: `node tests/erosion-perf.mjs` (romdev, GL and WebGPU, with the pass timers); two builds side by side:
`node tests/erosion-compare.mjs a.wasc b.wasc out/dir`; the sound as WAV, checked: `node tests/erosion-sound.mjs out/dir`.
