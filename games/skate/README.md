# skate (working title)

Skateboarding for one to four players in split screen. Five original parks (a concrete park with a bowl, a street
plaza, a mega ramp, rooftops, a timber yard of wooden ramps), a board that rides ramps as physics says, and flips,
grabs, spins, grinds and manuals linked into combos. Free skate, a two-minute score attack with each park's goals and
high score, and score battles.

| app | is |
|---|---|
| `skate` | the game |
| `skate_auto` | bots skate a score battle on each park in turn (hosts that send no input, the gates) |
| `skate_bench` | four bots in a four-way split on the mega ramp park (the perf gate's scene) |
| `skate_check` | native only: the ramp physics check, the park check, the soak |

Controls (pad, keyboard): steer with the stick or d-pad (WASD, arrows). Press forward to push and back to brake. South pops (K, Space), west flips
(J), east grabs (L), north grinds (I), either shoulder is a manual (U, O), back goes to a start point (R). The stick
picks which flip or grab, and spins in the air.

**Find a line.** Tap Back (R) to cycle starts. Each tap shows the spot’s name, its
number in the park and a trick tip for three seconds. Try Sunnyside’s Flat Bar.
Push straight ahead for about two seconds. Crouch near the end of that push,
release to pop, then tap grind as the board comes down.

**Save a spin.** At Sunnyside’s first start, push for a second and pop a full ollie.
Flick left or right for about a sixth of a second, then center the stick. If the board
is coming down crooked, tap grind (I) as the strip turns gold. **Scrub Slide** trades
speed for a ride away. A rail in reach still catches first. Holding grind early,
coming down fully sideways or missing a flip can still cost the line.

**Turn the save into 2,000 points.** Tap manual just after the slide starts.
Balance until Spring Pop lights up, then tap flip with the stick centered.
Roll away to bank all five tricks. Try it in the opposite direction.

**Try a rail line.** Jump toward a rail and press grind. Watch the thin strip under the balance meter.
When the cursor hits gold, tap flip to launch a **Last Bolt** into a flip. Tap manual just before landing
to pump the board and carry speed to the next obstacle. Holding manual earlier gives a normal link.
Press manual again to finish the line and bank the score.

**Shift trucks.** Catch a long rail with the stick centered for Twin Truck. After the board
settles, hold forward and tap grind again for Nose Run. Stay on for a fifth of a second,
then hold back and tap grind for Tail Drag. Try flipping out on gold to finish the line.
Each truck scores once per grind, and you still need to balance left and right.

**Rail Transfer.** Take Sunnyside’s Flat Bar start. Grind the red rail until the gold
one is alongside you. Push the stick all the way toward it as you tap pop, then
center the stick and tap grind on the way down. Catch the second rail for 250 points
and another combo step. Try a Last Bolt off the end of the first rail for extra height.

**Try a different route in each park.** From each named start, grind the first bar.
The prompt shows the reachable side as you ride. Push all the way over as you pop,
centre the stick, then tap grind when the catch prompt changes to “catch now”.

| Start | Route |
|---|---|
| Civic Plaza · Flat Bar | Jump left onto the pink downhill rail. |
| Big Sky · Practice Rail | Take the short teal rail on the left or stay on longer to reach orange on the right. |
| Rooftops · Roof Rail | At a sideways arrow, jump right from red to gold. Keep your speed and pop straight at a white arrow to catch the lower gold rail across the alley. |
| Timber Yard · Yard Rail | Jump right onto the high orange rail behind the halfpipe. |

**Snap Catch.** Flip off a ramp. As the cursor reaches gold, press and hold grab through
the end of the flip for 125 points and an extra combo step. Holding early still grabs the
board. Release before landing to bank the line, or try chaining into Late Release.

**Flip Relay.** Start at Sunnyside’s North Quarter and push straight up the wall.
Just as the wheels leave the lip, center the stick and tap flip. When the timing
strip reaches gold, tap down and flip together for a Shove Spin. Finish both
rotations for 175 extra points and another combo step. You can pair any two
different flips if you have enough air. Land the line to keep the points.

**North Quarter challenge.** Chain Flip Relay into Drop Pump. On the way down
press manual on gold and hold through the transition. Center the balance meter,
wait for Spring Pop to charge and flip out to bank all seven steps. Aim for 6,000.

**Late Release.** Hold a grab for a fifth of a second. Release in the gold zone just before
the wheels touch down for an extra 150 points and a combo step on a clean landing.
Let go earlier to keep the ordinary grab points. Hold through touchdown and you bail.
Try releasing into a manual to carry the bonus to the next obstacle.

**Spring Pop.** In a manual or nose manual, use forward and back to keep the cursor between
the gold marks for 0.6 seconds. When they fill, tap flip for a full-height jump without crouching.
Try it on the way out of a rail line to clear the next obstacle. A wobble drains some charge.
An early flip still works at normal height.

**Gold wheels.** Each park has five tokens. Aim for the wheel over Sunnyside’s North Quarter
and carry enough speed to rise above the lip. Each player can collect the same wheel once per run.

**Drop Pump.** Build speed into Sunnyside’s North Quarter and ride straight off the lip.
On the way down, press manual as the white cursor reaches gold. You’ll gain speed on a clean
re-entry. Release to bank at the bottom or keep holding to roll into a manual and flip out.

**Last Line.** Start a combo before time runs out in Score Attack or Score Battle. You get ten more
seconds to link tricks. Bank early to protect your lead or risk a manual into another trick. If the
countdown runs out on a rail or in the air, finish the move and land it. A bail costs the whole line.

In Free Skate, hold grab and tap back while rolling to save your approach. Hold grind and tap back to
retry at the same speed, even after a fall. Each player has a separate start for the current run.

**Spot best.** Save a start before a trick. The first combo you bank sets the target.
Retry and try to beat it. A bail ends the attempt, and saving a new start clears the target.
Try a simple flip first, then use the same approach to land in a manual and flip out.

`DESIGN.md` has the rules, the parks, how the board works, how the riders are posed and the tests. `tools/chars/make-skaters.mjs` makes the four
skaters; `tools/make-art.sh` makes the launcher art from the game's own frames.

```sh
node tests/skate-physics.mjs   # the board against ramp physics (a naive solver as the control)
node tests/skate-parks.mjs     # nothing floats, every line skateable, the bots' routes hold (four controls)
node tests/skate-soak.mjs      # 30 game minutes at 1 to 4 players
node tests/skate-carve.mjs     # both stances through two turns, checking wheel contact against a rigid control
node tests/skate-push.mjs      # arm swing and the return to cruise, four riders in both stances
node tests/skate-flips.mjs     # toe and heel flicks, tail scoops and catches for all nine flips in both stances
node tests/skate-feel.mjs      # a pad run and two bot runs: tricks land, the camera holds, the feet stand where a skater's do
node tests/gate.mjs --gates-file skate-gates.json
node tests/skate-perf.mjs      # the 890M at 1080p High, four-way split
node tests/skate-look.mjs      # each park's frames: contrast, not washed out; the sunset sky does not band
node tests/skate-cam.mjs       # the chase camera back behind the rider after vert air
node tests/skate-flash.mjs     # eight seconds of the bots through the engine's flash check (WCAG 2.3.1); an 8 Hz strobe must fail
node games/skate/tools/bake.mjs # rebake every park's lightmap (after a park changes shape)
```
