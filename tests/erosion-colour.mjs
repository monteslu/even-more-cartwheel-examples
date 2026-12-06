// erosion: the canyon is warm sandstone, never black and white. The game cart is loaded as a player's host loads it
// (no deterministic seed: the warm-up spread over frames under the loading screen, which a deterministic run does
// inside one frame), on GL and on WebGPU, and the title's walk is shot at FRAMES. Each frame must be the colour of the
// canyon: at most BAD_SHARE of its pixels clipped (luma under 24 or over 232) or grey (chroma under 16), and a mean
// warmth (red less blue, 0-255, over every pixel) of at least WARM. Erosion 0.76.1 failed both on a player's host (the
// sun's shadow map held as the loading screen's shader phase drew it, a map of a few objects: the rock black with
// white streaks, the sand blown to white, 40 to 60% of the frame clipped or grey, warmth under 20) while its tests,
// all deterministic, passed.
// CONTROL, which must fail: each frame turned into 0.76.1's picture (its colour taken out and its contrast raised
// three times about a middle grey, as its exposure did). `--cart <path>` checks another cart (0.76.1's release cart
// must fail: a manual control).
//   node tests/erosion-colour.mjs [--gpu gl,webgpu] [--cart build/cart-wgpu/carts/erosion.wasc] [--out out/gate/colour]
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { call, cartPath } from './lib/romdev.mjs';
import { readPng } from './lib/png.mjs';
import { judge, blackAndWhite } from './lib/erosion-colour.mjs';

const args = process.argv.slice(2);
const opt = (k, d) => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : d; };
const GPUS = opt('--gpu', 'gl,webgpu').split(','), CART = resolve(opt('--cart', cartPath('erosion'))), OUT = resolve(opt('--out', 'out/gate/colour'));
const FRAMES = opt('--frames', '400,900,1200,2000').split(',').map(Number);
mkdirSync(OUT, { recursive: true });

let fail = 0;
for (const gpu of GPUS) {
  const session = `ero-colour-${gpu}-${process.pid}`;
  const loaded = await call('loadMedia', { platform: 'wasmcart', path: CART, wgpu: gpu === 'webgpu' }, session, { timeoutMs: 300000 });
  if (loaded.gpu !== gpu) throw new Error(`${CART} runs on ${loaded.gpu}, not ${gpu}`);
  try {
    const looks = FRAMES.map((f) => ({ frame: f - 1, shot: join(OUT, `${gpu}-${f}.png`) }));
    await call('frame', { op: 'step', frames: Math.max(...FRAMES), looks }, session, { timeoutMs: 900000 });
  } finally { await call('host', { op: 'shutdown' }, session).catch(() => {}); }
  for (const f of FRAMES) {
    const { w, h, rgb } = readPng(join(OUT, `${gpu}-${f}.png`)), n = w * h;
    const j = judge(rgb, n), c = judge(blackAndWhite(rgb, n), n);
    console.log(`${j.ok ? 'ok  ' : 'FAIL'} ${gpu} frame ${f}: ${j.text}`);
    if (!j.ok) fail++;
    if (c.ok) { console.log(`CONTROL PASSED (a failure): ${gpu} frame ${f} as 0.76.1's black and white: ${c.text}`); fail++; }
    else console.log(`ok   control fails as it must: ${gpu} frame ${f} as 0.76.1's black and white: ${c.text}`);
  }
}
process.exit(fail ? 1 : 0);
