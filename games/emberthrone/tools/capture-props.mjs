// capture-props.mjs: frames of every place the generated props stand (barrels, crates, sacks, braziers, pillars;
// tools/ai-props), from the emberthrone_auto CART through romdev (scripts/romdev-shot.mjs), for looking at them in
// the world's light beside the hero: at the route point that pages the region in (`from <n>`), with the camera held
// where a player's would stand (`groundcam`: a few metres off, a little above head height, looking down at the prop).
// The frames come out at out/props/<tag>/<gpu>/<shot>.png; run it for a cart before and after a change and set the
// two side by side. One frame at a time: romdev is shared.
//
//   node games/emberthrone/tools/capture-props.mjs <cart.wasc> <tag> [gl|webgpu|both] [shot ...]
import { spawnSync } from 'node:child_process';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { mkdirSync } from 'node:fs';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '../../..');
const [cart, tag, gpuArg = 'both', ...only] = process.argv.slice(2);
if (!cart || !tag) { console.error('usage: capture-props.mjs <cart.wasc> <tag> [gl|webgpu|both] [shot ...]'); process.exit(2); }
// [name, route index, target x, z, camera yaw (degrees: the camera stands that way from the target), distance, height
// above the ground under the camera, height looked at]
const SHOTS = [
  ['meadow-a', 1, 141.5, 256, 60, 4.5, 2.2, 0.5],
  ['meadow-b', 1, 190.5, 250.5, 300, 4.5, 2.2, 0.5],
  ['meadow-c', 1, 150, 222, 30, 4.5, 2.2, 0.5],
  ['meadow-d', 1, 174, 272, 330, 4.5, 2.2, 0.5],
  ['keep-a', 180, 50, 216, 120, 4.5, 2.2, 0.5],
  ['keep-b', 180, 78, 216, 200, 4.5, 2.2, 0.5],
  ['keep-brazier', 180, 70, 205, 225, 5, 2.2, 0.9],
  ['throne-braziers', 182, 55, 108, 180, 13, 4.0, 1.0],
  ['canyon-pillars', 11, 174.5, 73.9, 254, 8, 2.2, 2.0],
  ['marsh-pillars', 21, 276, 263, 180, 12, 2.4, 2.4],
  ['heights', 39, 455, 146, 200, 4.5, 2.2, 0.5],
  ['spire-a', 60, 172, 484, 90, 4.5, 2.2, 0.5],
  ['spire-b', 60, 230.5, 459, 270, 4.5, 2.2, 0.5],
];
const gpus = gpuArg === 'both' ? ['gl', 'webgpu'] : [gpuArg];
let bad = 0;
for (const gpu of gpus) {
  const O = join(ROOT, 'out/props', tag, gpu);
  mkdirSync(O, { recursive: true });
  for (const [name, from, tx, tz, yaw, d, h, aim] of SHOTS) {
    if (only.length && !only.includes(name)) continue;
    const ya = (yaw * Math.PI) / 180;
    const cx = tx + Math.sin(ya) * d, cz = tz + Math.cos(ya) * d;
    const pitch = (-Math.atan2(h - aim, d) * 180) / Math.PI;
    const args = [join(ROOT, 'scripts/romdev-shot.mjs'), resolve(cart), '150', join(O, name + '.png'), '--size', '1920x1080',
      '--cmd', `from ${from}`, '--cmd', `groundcam ${cx.toFixed(2)} ${cz.toFixed(2)} ${h} ${pitch.toFixed(2)} ${yaw}`, 'ADV_NO_HUD=1'];
    if (gpu === 'gl') args.push('--gl');
    const r = spawnSync('node', args, { encoding: 'utf8' });
    if (r.status) { bad++; console.log(`FAIL ${gpu} ${name}: ${(r.stderr || r.stdout).trim().slice(0, 400)}`); } else console.log(r.stdout.trim());
  }
}
process.exit(bad ? 1 : 0);
