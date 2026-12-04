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

The canyon assets in assets/ are made by the tools in tools/erosion and kept in the repository: to make them
again, `npm install --prefix games/erosion/tools/erosion`, then
`node games/erosion/tools/erosion/build-course.mjs 303 808 777` (the courses, about five minutes each),
`build-canyon.mjs` (his own canyon, for the port's look checks) and `build-sky.mjs`. Each is packed
(tools/erosion/pack-canyon.mjs: quantized, meshoptimizer-coded). Frames: `node tests/erosion-port.mjs` (romdev).
GPU time: `node tests/erosion-perf.mjs` (romdev, GL and WebGPU, with the pass timers); two builds side by side:
`node tests/erosion-compare.mjs a.wasc b.wasc out/dir`; the sound as WAV, checked: `node tests/erosion-sound.mjs out/dir`.
