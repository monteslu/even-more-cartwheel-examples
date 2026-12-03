// The frames the launcher art is composed from (out/art/narrowline/<name>.png, 3840x2160, no HUD), each from the
// narrowline_auto CART through romdev (the bot rolling the course): one load a frame, the course and the place along it
// as debug requests, then ONE frame step and a screenshot. romdev is shared: one host at a time.
//   TARGETS=cart-wgpu scripts/build.sh narrowline_auto, then node games/narrowline/tools/capture-art.mjs [name ...]
//   (ROMDEV_URL or ROMDEV_PORT name the server; then node games/narrowline/tools/make-art.mjs)
import { mkdirSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { call, cartPath } from '../../../tests/lib/romdev.mjs';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '../../..');
const OUT = join(ROOT, 'out', 'art', 'narrowline');
mkdirSync(OUT, { recursive: true });
// name, the course, metres round it, frames the bot rolls on from there
const SHOTS = [
  ['ember', 'course-303.bin', 20, 300],
  ['ember-deep', 'course-303.bin', 95, 300],
  ['copper', 'course-808.bin', 60, 300],
  ['salt', 'course-777.bin', 140, 300],
];
const want = process.argv.slice(2);
for (const [name, course, at, frames] of SHOTS) {
  if (want.length && !want.includes(name)) continue;
  const session = `nl-art-${name}-${process.pid}`;
  let loaded = false;
  try {
    await call('loadMedia', { platform: 'wasmcart', path: cartPath('narrowline_auto'), preferredSize: { width: 3840, height: 2160 } }, session);
    loaded = true;
    await call('wasm', { op: 'command', text: 'env NARROWLINE_NO_HUD=1' }, session);
    await call('frame', { op: 'step', frames: 240 }, session);
    await call('wasm', { op: 'command', text: `course ${course}` }, session);
    await call('frame', { op: 'step', frames: 240 }, session);
    await call('wasm', { op: 'command', text: `place ${at}` }, session);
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
