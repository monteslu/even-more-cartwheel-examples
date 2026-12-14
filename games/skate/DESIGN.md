# skate (working title)

A skateboarding game for one to four players in split screen: open parks to skate, a board that rides ramps the way
physics says it should, flips, grabs, grinds and manuals linked into combos, and timed runs with goals and a high
score. Everything is original: the parks, the skaters, the trick names.

## Play

| | pad |
|---|---|
| steer, push (up), brake (down), balance a manual (up and down) or a grind (left and right) | left stick or d-pad |
| crouch, let go to pop (an ollie) | south |
| flip (the stick picks which: nine flips) | west |
| grab, held for points (the stick picks which: nine grabs) | east |
| grind, near a rail, a ledge's lip or a coping | north |
| Scrub Slide, tap on gold before a crooked landing | north |
| pop out of a grind or launch directly into a directional flip | south or west |
| manual (hold for a link, tap just before landing for a pump) | either shoulder |
| Free Skate only, save a rolling start or retry it | hold east or north respectively and tap back |
| back to a start point (each press the next one) | back |
| pause (in a run the menu also has Restart run, and Change park back to the setup) | start |

The game binds no keys: every wasmcart host maps the keyboard to pad 0, so a keyboard plays as that pad.

A flip pressed on the ground pops and flips at once. In the air the stick spins the rider (spins score by the 180).
Landings are judged: the board's heading against the run along the surface (within 26 degrees clean, 49 sketchy and
slower, more a bail), its up against the surface, a flip still turning or a grab still held (a bail), how hard it came
down. A trick adds its points to the combo; the combo's sum is multiplied by its count of tricks and banked a fifth of
a second after a landing that a manual or a grind does not link. A bail loses the combo. A landing missed by a
little (just past sketchy, a flip a few frames short, a grab let go late) at a pace a skater can run off (under 7 m/s)
onto ground flat enough to run on is a run-out: the rider steps off and runs it out on foot and is back on the board
at a jog after 0.9 s, where a fall takes 1.6 (tests/skate-runout.mjs). The same trick twice in one
combo is worth half, then a quarter.

Scrub Slide gives the player a way to turn a partial spin into a new line.
Tap grind during the last six ticks before landing on nearly flat ground.
A rail catch takes priority. With the deck about 26 to 49 degrees off line,
a slide keeps 85% of speed instead of 70%. Between 49 and 72 degrees it saves
the combo at 55% speed. Either earns 75 base points and one trick. The slide
requires a normal impact speed below 7 m/s and cannot save vert re-entry,
an unfinished flip or a held grab. The usual link window stays open. A manual
after the slide can charge Spring Pop, but the skid earns no clean landing pump.

The last six ticks of a flip offer two routes. Holding a fresh grab through the
catch scores Snap Catch. Tapping a different flip in that window queues it for
the next tick after the catch. Completing it adds Flip Relay (175 base points
and one combo step). Grab takes priority if both are pressed. A late second flip
can still score its ordinary points. A bail loses the whole line.

### Rail exits and landing timing

On a rail with the board pointing along it, ride for 12 ticks, then tap grind with forward
or back to load the front or rear truck. The rider has to stay on for all 12 ticks of the
shift to earn 150 base points and another combo step. Each truck counts once per grind,
including the one used on entry. Balance and speed carry through the shift. Left and right
still correct wobble, even during a diagonal input. Pop or flip can interrupt at any time.

A fresh flip press on a grind launches the board and queues the stick-selected flip. Pop still gives a
plain exit. Either can earn Last Bolt after a quarter second of grinding at 2 m/s or faster. A thin
bar below the balance meter tracks the last second before an open rail end. The final 0.20 s is gold.
Launching there adds a 180-point trick and raises the vertical impulse from 3.6 to 4.55 m/s. A join
between rail segments gives no bonus. Timing uses travel direction, including on reversed runs.

For a pumped manual, press either shoulder in the six ticks ending at touchdown. A clean, rolling
landing with a live combo adds 90 points to the manual after repeat discounts. The rider gains up to
1.25 m/s, capped at normal push speed. Faster riders keep their speed. Holding early still links.
Both rewards stay at risk until the combo banks. A higher chime confirms a timed input.

A Drop Pump connects vert air to the next obstacle. Clear the lip by more than 25 cm and
press manual in the same six-tick window before a clean return to the steep wall. The HUD estimates
contact from downward speed and the surface below the board. The simulation judges actual contact.
A queued grind takes priority. The pump adds 120 base points and the same speed boost as a pumped
manual. It keeps the combo live for up to one extra second on the wall. As soon as the surface
levels out, holding manual links onto two wheels. Releasing leaves the usual 12 ticks to bank.

Free Skate practice starts keep position, velocity, facing, stance and surface for one rider. Save on
four wheels on flat or gentle ground. Retrying drops the active combo and clears queued tricks.
Collected tokens, banked points and bails stay recorded. A new run clears the starts.

Modes: free skate (no clock), score attack (two minutes, the park's seven goals: three scores, its five tokens, a
10,000 point combo, its named gap, a grind of its named rail held long enough; the park's high score saved), score
battle (two minutes, two to four players, the most points wins). A pad joins mid run with its south button.

At zero each active combo gets up to ten seconds of extra linking time. Each seat finishes
independently on a bank, bail or reset. Once the extra time runs out the next ground contact
banks the line, including a manual already on the ground. The rider can finish a grind and its
exit but cannot catch a fresh rail. The winner is decided after every seat finishes.

## The parks

Built in code from a kit (src/park.c): ground with holes, quarter pipes (a circular transition, vert above the radius,
a deck and steel coping), banks, kickers, bowls (a rounded rectangle swept with a quarter pipe's profile, coping round
the rim), boxes, ledges, rails on posts, stairs with handrails, low walls. Every piece writes its triangles (each with
smooth corner normals: a curve is a curve to the board), the edges to grind (linked end to end, so a grind carries on
round a bowl), and the points it stands on. src/parks.c lays out five:

- **Sunnyside**: a concrete park, a deep bowl with a little vert, two long quarter pipes facing across, a funbox,
  granite ledges, a flat bar, a kicker over a picnic table.
- **Civic Plaza**: a street plaza, a raised terrace with six-stair sets and handrails, banks up to it, ledges, a
  fountain with a grindable rim, manual pads.
- **Big Sky**: the mega ramp, a 14 m roll in, a kicker over a 10 m gap onto a landing slope, a giant quarter pipe,
  and a practice area.
- **Rooftops**: four roofs stepping down over the street, gaps to ollie, a kicker over the widest, parapets and rails
  to grind, AC units, a bank up from the street.
- **Timber Yard**: wooden ramps, a vert halfpipe, a spine, a mini ramp, a pyramid with banks on four sides.

Each park lists its lines: a start point, a speed to push to, and a feature (a quarter pipe's air, a rail, a ledge, a
gap, a manual pad). The back button cycles the start points.

**The bots** (src/bot.c, the auto cart's skaters) go from line to line on the board. A route planner (src/nav.c) lays
a half-metre grid over the park: each cell's floor, and everything that stands in the way (walls, ramps' faces,
rails, a ledge's side) as bands of height, so a cell is blocked for a rider when something is in it from 4 cm to
1.7 m over its floor. A bot moves to a neighbouring cell along the floor, up a bank only straight up its fall line
with room either side, or off an edge onto a floor up to 4.2 m below (never up one). After a line it floods the park
from where it is, picks a line whose start it can reach (the nearer the likelier, not the same one twice running)
and skates there through the real controls: it follows the route a few metres ahead, pushes to a cruising speed,
slows for a turn (a stop and a pivot for a turn about), takes a run at a bank and comes into the start along the
line's heading. A start no wheels reach (the mega ramp's roll in, a higher roof, a ramp's deck) is walked to: back,
as a person would carry the board up, about one start in five.

**The park check** (tests/skate-parks.mjs, `skate_check parks`): nothing floats (each piece's footing stands on
another piece within 2 cm, or on the ground), every line is skateable (a bot skates it through the real controls
and does its feature) and the bots' routes hold (two bots skate each park for three minutes: no route given up).
Its controls must fail: a piece lifted 30 cm, a wall across a rail's approach, a kicker cut short under its gap, a
planner that goes straight through the park (its routes run into things).

## The board

src/skater.c is a custom controller with swept contact against the park's triangles, not the engine's rigid bodies.
The decision was measured (tests/skate-physics.mjs): a body stepped once a tick on the mesh (the "naive" solver: one
discrete step, faceted normals, a contact test at the end of the step) sends 13 of 108 fast landings through a landing
slope; the game's solver sends none. At mega ramp speeds a tick is a third of a metre.

- Rolling: substeps of at most 5 cm. Gravity along the surface, the push, rolling resistance and air drag, the steer
  turning the velocity about the surface normal. The board is put back on the surface by a short cast along the normal
  and the velocity is turned with the normal (a rotation, so speed is kept: a quarter pipe's apex is v^2 / 2g within
  0.3% and it gives the speed back within 0.3%). A crest of more than 11 degrees at speed, or no surface under the
  board, and it is in the air. A wall ahead (a cast at the trucks' height) turns the velocity off it, or bails a rider
  who hits it head on and hard.
- The air: ballistic, the step from the last point to the next cast against every surface (no tunnelling at any
  speed). Off a vertical wall the flight keeps to the plane of the coping, 5 cm out over the ramp, so the rider comes
  back down onto the vert and keeps the speed (a 10 m/s vert air gives back 9.99 m/s). The board follows the flight's
  pitch, so a landing slope meets it square. Vert air is drawn with its real attitude: the board leaves at the angle of
  the ramp's face where it took off and turns toward level about the coping's line only as far as the air's height
  allows (a 2.5 m air a little over half way, at its top), back at the face's angle by the coping, so it lands
  square on the wall.
- Grinds: a press near a rail, a ledge's lip or a coping (within 55 cm across, moving along it) snaps the board on;
  it slides with gravity and friction along the linked runs; the balance meter wobbles harder the longer it goes.
- Manuals: a balance meter on up and down.

## The look

Each park has a setting out to the horizon and a light of its own (src/scenery.c):

| park | setting | light |
|---|---|---|
| Sunnyside | a beach town: a boardwalk with palms and slatted shade shelters along the east fence, sand with huts, umbrellas and lifeguard towers, a pier into the sea; pastel two-storey streets to the west, wooded hills behind | golden hour: the sun low, long shadows, warm haze |
| Civic Plaza | autumn street trees and stepped towers around a square of staggered limestone flags | morning light reflected in damp stone |
| Big Sky | a desert festival with a sunburst truss over the vert wall, shaded grandstands, runway markings and mesas beyond the paddock | low amber sunlight through canyon dust |
| Rooftops | downtown with elevated trains, construction cranes and air conditioners on the roof | last light on wet tar, windows lit along the tracks |
| Timber Yard | a lumber yard: board stacks on bearers, log piles, a corrugated mill with a travelling hoist; pine forest on the hills round it, mountains behind | an early morning: gold light through cool air |

Sunnyside’s pier wheel turns once every 84 seconds. One mesh carries the twin rims, trusses and suspension pins.
The 16 cabins share an instanced mesh. Each cabin follows its pin while its axes stay vertical. The run clock stops
the wheel during pause. Run `node deps/cartwheel-engine/tools/with-gpu-suite.mjs pier node tests/skate-pier.mjs`
from the repository root to track a cabin in OpenGL and WebGPU and check a park reload.

How it is drawn: the near scenery is merged into one mesh per surface (its colour map only: it is seen from tens of
metres off, and nothing out there casts into or takes from the sun's map) (facades, brick, glass, roofs, trim, paint, steel,
wood, sheet metal, lumber, car paint, the lamps' glow), each a procedural texture with world-scaled coordinates, so a
window is a window's size on every building: a whole town is a dozen draws. Trees are layered cards of a foliage texture (alpha cut, their
normals out from the crown so it shades as a volume), instanced; past 220 m a tree is two or three crossed cards.
Cars are extruded side profiles (bonnet, raked windscreens, glasshouse, wheels with hubs). Clouds are cumulus cards
with sunlit tops. The near facades carry sill courses and piers that stand out of the wall. A colour grade (a .cube
LUT from tools/make-lut.mjs: a gentle S-curve and a little saturation) follows the tone curve. The ground is one radial mesh round the park, flat near it and rising into hills and
mountains far off; the far skyline is an impostor, a band of towers painted on a ring at 650 m (alpha cut). Height fog
in each park's haze colour, with the sun's scatter, gives the distance its air; the sky dome is the mood's own gradient
and clouds, dithered (a noise texture finer than a pixel, a level or so of the screen's 8 bits deep): a sunset's
gradient over a few levels would otherwise band.

The park itself is lightmapped: its surfaces are baked (`SKATE_BAKE=<dir>` on a native build writes
`assets/lightmaps/park<n>.cwlm`): the sky's light with its occlusion (the dark under a coping's lip, the corner where a
ramp meets the ground, the inside of a bowl) and the sun's bounce. The sun's direct light stays real time, so the
skaters cast their shadows on the park and the ramps on each other. The shadow camera sits 130 m up the sun vector
from the park centre, halfway through its depth range, so riders on the sunny side still cast shadows. The surfaces are procedural PBR sets (src/gfx.c):
trowelled concrete with joints, hairline cracks, water stains and worn wheel paths; asphalt with sealed cracks and
patches; plywood with seams, screw rows and scuffs; painted steel with chipped flakes and scratches; pavers; brick
with windows. Decals on top: wax along every ledge and coping (dark and glossy), our own tags and stickers on the
walls, skid marks on the ground, each kept only where all four corners lie on its surface.

Run `node games/skate/tools/chars/make-textures.mjs` from the repository root to prepare the shared fabrics.
Then run `node games/skate/tools/chars/make-skaters.mjs` to regenerate the four skinned GLBs. The skaters
share a 40-joint skeleton. Each clavicle carries the arm socket and shares the weight of the sleeve with
the upper arm. The fingers curl around the deck on a grab. Facial morphs handle blinks, exertion and impact.

Keep the fabric loose at the hem and let the sleeves taper from the deltoid into the elbow.
Run `node tests/char-builds.mjs skate` to check all four clothed silhouettes and
`node tests/skate-eyes.mjs` to check the front of each eye. The lids pivot around the
centre of the eyeball. Use that point to check for a hole in the pupil after a loft change.

The deck and rider move over baked scenery. The rider samples the lightmap below the board
once per frame. The face and body use separate copies of their skin materials for each seat,
so two players on the same character can stand in different light. A small amount of light
scaled to the park exposure keeps the face readable inside the hood. The ground adds a
colour cast that eases across seams over roughly a tenth of a second. Both terms use the
skin albedo in the emissive channel, an approximation of reflected light. No extra draw
or screen pass is needed. Check the shaded side of Dex's face in Sunnyside and the lit
side of Nova's face in Civic Plaza after adjusting the strength.

Each rider has a distinct stance. Kai leads with a low shoulder, Nova opens her arms wider, Dex bends
deeper and Marlo stands taller. These offsets affect presentation only. Each frame, src/pose.c
asks for where each foot stands on the deck and how it turns, how far the knees bend, where the hips sit and how far
the pelvis, chest and head turn toward the nose, and eases the body toward it; the hips' height is solved from the
knee bend wanted, and the legs (and a grab's hand) with two-bone IK onto the deck as it is drawn. The targets follow
how skaters ride (coaching guides, ollie studies, a motion-capture set of a skater, measured):

- **Stance**: side on, feet about shoulder width, the front foot just behind the front bolts turned 40 degrees toward
  the nose, the back foot across the back bolts, knees bent about 50 degrees; the pelvis open 20 degrees toward the
  nose, the chest 35, the head on round to 70 to look down the run; arms loose, the front one toward the nose. A
  rider is regular (the left foot forward) or goofy (the right): the setup's STANCE row for the first player, up or
  down on the stick for the others. Goofy is posed as regular and mirrored, every bone taking its partner's turn
  reflected across the body (src/pose.c rig_mirror), so every trick has its goofy twin, a kickflip turning the other way.
- **Push**: the front foot turns along the board and the body with it; the back foot steps down beside the deck on
  the toe side, drives back past the tail while the front knee bends, rolls off the toe and swings forward. Arms
  swing against the legs. As speed rises, the shoe spends less time on the ground and more in recovery.
  The pushing foot’s distance behind its pavement contact drives the turn of the chest and the
  opposite swing of the arms. The pelvis folds over the supporting knee. At the speed limit the
  foot returns to the tail and stays there through small changes in speed from drag.
- **Foot brake** on gentle grades. The front foot pivots over the truck and carries the rider while the back
  sole slides along the pavement. The trailing leg draws in as speed drops. Switching between a push and
  braking keeps the shoe beside the deck. Riding tail first, charging a pop or entering a manual keeps it aboard.
- **Carve and pump**: the body leans as far as the turn asks (atan(v w / g)), knees over the toes for a toe side turn,
  hips back over the heels for a heel side one, the chest and head leading; a transition's curve bends the legs.
- **Ollie**: the crouch winds up (knees to 100 degrees, the back foot onto the tail, the front foot back toward the
  middle); the pop noses the board up 26 degrees about its back wheels with the tail on the ground a few frames, the
  front foot drags up the grip and levels it by a fifth of a second, the knees pull up at the top, the legs stretch
  for the landing and the knees take it (to over 100 degrees on a hard one) and come back up.
- **Flips**: the front foot flicks off the nose (over the heel edge for the kickflip way, the toe edge the other) and
  both feet lift while the board turns beneath them. The front ankle pivots about the sole. A toe flick
  points the toe down and a heel flick lifts it. A shove adds a rear-foot scoop and a counterturn of the
  shoulders. On flat ground the rider glances at the bolts, then looks ahead. The back foot catches first.
- **Grabs**: the knees pull the board up to the hand at the grab's place (nose, tail, toe or heel edge), the free arm
  out or up. **Grinds**: knees bent over the grinding truck, arms out and seesawing with the balance. **Manuals**:
  the hips over the rolling truck, that knee bent, the other leg straighter.
- **Bails**: the body braces as it goes (knees bent, chin tucked, arms in), and a ragdoll (src/rag.c, after the
  brawler's) tumbles from that pose over the park's triangles, presentation only; the camera follows the body from
  further back. **Run-outs**: the rider turns to run, strides on the ground with the arms pumping (about 1.1 m a
  stride), the board rolling on ahead and slowing until the rider catches it and steps back on.
- **Hair**: the ponytail, a fall of hair down the back, the headband's tails and the ends of a cap's tufts hang from
  the two hair bones, which the engine's spring (SpringBone3D, one chain from the head) swings: they lag behind a
  pivot, a carve, a pop or a landing, sway and settle back to their hang, kept out of the head and the upper back.
  The rider's own pose (pose.c) leaves those two bones to it. Stiffness 250, damping 25 (near critical, so a push's
  bob never builds the swing up), at most half a radian off the hang.

The grip has a chevron at the nose and two cuts across the tail. These marks and the
ends of the board carry the player colour. The artwork between the trucks follows the
rider selection. Kai rides a sunset, Nova has rings, Dex has lightning and Marlo has
moonlit surf. A shared texture on each board keeps the grain and the prints aligned
through flips. The white gutter between the two faces leaves the maple plies visible.
Run `node tests/skate-prints.mjs` to capture the same flip with each skater in seat one.
Set `CW_GPU=webgpu` to check the other renderer.

The deck rocks about the line between its axle centres. On a carve the front and rear hangers counter the roll
and steer in opposite directions. A toe turn leads with the chest and a heel turn sits back over the heels.
Each wheel pair shares one mesh and spins about its axle. Rolling backwards reverses the printed bands.
The wheels coast through jumps. A soft shadow below the board fades as a manual lifts one axle.

A landing kicks up a puff of dust and a grind throws sparks. For judging the posing,
tools/strips.sh lays frames of every state side by side (tools/strip.mjs: the native app paused and stepped on its
debug channel, a scripted pad from tools/pads/ or a bot, SKATE_VIEWCAM to set the camera round the rider).

The cameras ride low behind each skater along its run, pull back and widen the lens with speed (58 to 71 degrees),
and in vert air stay down at the coping's height and look up at the rider, so the height shows. When the run turns
right about (down out of vert air, rolling back from a wall) the camera swings round the rider at up to 2.2 radians a
second, to the side it last swung to. They pull in when a wall is in the way. No camera ever shakes.

## Tests

| test | checks |
|---|---|
| tests/skate-physics.mjs | the board against ramp physics; the naive solver as the control |
| tests/skate-parks.mjs | nothing floats, every line skateable, the bots' routes between lines hold; four controls (a straight-line planner among them) and each park's bake made for its shape (a lifted piece as the control) |
| tests/skate-soak.mjs | 30 game minutes at 1 to 4 players, every park; a NaN control |
| tests/skate-brake.mjs | checks rear sole height, clearance, weight shift and direct push reversals in regular and goofy stances |
| tests/skate-strides.mjs | tracks both forefeet through four pavement contacts and a staggered remount, checks forward board travel in regular and goofy stances |
| tests/skate-flips.mjs | checks both stances after mirroring, including the flick direction, tail scoop, shoe clearance during rotation and rear-first catch |
| tests/skate-feel.mjs | a person's twelve seconds on a pad, and a bot on a rail and on a quarter pipe: every trick lands, the camera never jerks, the feet stay on the deck and stand where a skater's do in every state (each sole over the front bolts to the nose or the back bolts to the tail, across the deck's middle, on its top: measured on the posed skeleton); a mistimed flip and the feet together in the deck's middle as the controls |
| tests/skate-gates.json | the auto cart on every host, frames and simulation state exact |
| tests/skate-perf.mjs | the 890M at 1080p High, four-way split |
| tests/skate-look.mjs | every park's chase-camera frames have contrast and are not washed out: mean luma 95 to 128, its spread 55 or more; two stops over as the control. The sunset sky does not band (40% or fewer of its pixels the colour of the one above; undithered as the control) |
| tests/skate-cam.mjs | the chase camera comes back behind a rider after vert air (behind on 80% of the frames from one to two and a half seconds after each landing, never within 2.3 m); the old lerp toward the run as the control |

## Performance

The perf gate's scene (skate_bench): four bots on the mega ramp park in a four-way split, 1920x1080, High, on the
890M: 2.6 ms of GPU a frame on GL, 3.8 ms on WebGPU (the bound is 4.5; a two-player split on each other park, 1.9 to 2.8 ms on GL and 3.2 to 4.1 ms on WebGPU), settings to the horizon included. What paid for it: the scenery merged into a mesh per surface and the forests instanced (a whole town is a dozen draws), the park's indirect light baked (no screen-space occlusion), no bloom (a sunny
afternoon has little to bloom; 0.8 ms), the sun's map at 2048 texels when the screen is split three or four ways (a
view is a quarter of the screen), one shadow map for every view (the pipeline draws it with the first view and the
others reuse it), one mesh per surface kind for the whole park.
