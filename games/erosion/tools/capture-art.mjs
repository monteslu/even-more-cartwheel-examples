// The frames the launcher art is composed from (out/art/erosion/<name>.png, 3840x2160, no HUD), each from the
// erosion_auto CART through romdev (the bot rolling the course): one load a frame, the course and the place along it
// as debug requests (the ball launched there at a run's speed: "launch"), then ONE frame step and a screenshot, timed
// to catch one of the course's features (the ball in the air off a kicker, a stone falling over its shadow, the
// chute, the ledge past a trench). romdev is shared: one host at a time.
//   TARGETS=cart-wgpu scripts/build.sh erosion_auto, then node games/erosion/tools/capture-art.mjs [name ...]
//   (ROMDEV_URL or ROMDEV_PORT name the server; then node games/erosion/tools/make-art.mjs)
import { mkdirSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { call, cartPath } from '../../../tests/lib/romdev.mjs';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '../../..');
const OUT = join(ROOT, 'out', 'art', 'erosion');
mkdirSync(OUT, { recursive: true });
// name, the course, metres round it the ball is launched from, its speed, frames the bot rolls on from there
const SHOTS = (await import('./art-shots.mjs')).SHOTS;
const want = process.argv.slice(2);
for (const [name, course, at, speed, frames] of SHOTS) {
  if (want.length && !want.includes(name)) continue;
  const session = `ero-art-${name}-${process.pid}`;
  let loaded = false;
  try {
    await call('loadMedia', { platform: 'wasmcart', path: cartPath('erosion_auto'), preferredSize: { width: 3840, height: 2160 } }, session);
    loaded = true;
    await call('wasm', { op: 'command', text: 'env EROSION_NO_HUD=1' }, session);
    await call('frame', { op: 'step', frames: 240 }, session);
    await call('wasm', { op: 'command', text: `course ${course}` }, session);
    await call('frame', { op: 'step', frames: 240 }, session);
    await call('wasm', { op: 'command', text: `launch ${at} ${speed}` }, session);
    await call('frame', { op: 'step', frames }, session);
    const file = join(OUT, `${name}.png`);
    await call('frame', { op: 'screenshot', path: file }, session);
    console.log(`${file}: ${course} at ${at} m`);
  } catch (e) {
    console.log(`capture ${name} failed: ${e.message}`);
    process.exitCode = 1;
  } finally {
    if (loaded) await call('host', { op: 'shutdown' }, session).catch(() => {});
  }
}
