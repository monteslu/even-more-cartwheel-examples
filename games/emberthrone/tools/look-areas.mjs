#!/usr/bin/env node
// look-areas.mjs: the world from the gameplay camera in each area, from one cart on romdev (one host a backend, the
// areas one after another on it: a `from <n>` request, one ranged step, one screenshot each), for judging the world's
// look before and after a change. Also reads the cart's wasm memory size and the engine's own peak (the `stats`
// request) once the last area is drawn.
//
//   node games/emberthrone/tools/look-areas.mjs <cart.wasc> <out dir> [--gpu gl|webgpu|both] [--size 1920x1080]
//        [--areas meadow,keep] [--frames 240] [--cmd "<request>"]...
//
// Writes <out dir>/<gpu>-<area>.png and <out dir>/<gpu>-memory.json. ROMDEV_URL / ROMDEV_PORT name the server.
import { mkdirSync, writeFileSync } from 'node:fs';
import { resolve, join } from 'node:path';
import { call } from '../../../tests/lib/romdev.mjs';

// route points (world.c build_route): the meadow's village road, the canyon floor, the marsh's pools, the keep's
// courtyard, the spire's stair, the throne top (the last point: the Ember King's fight)
const AREAS = { meadow: 1, canyon: 6, marsh: 20, wood: 28, heights: 39, underway: 58, keep: -3, spire: 61, throne: -1, ramp: -2 };
const args = process.argv.slice(2);
const pos = [];
let gpus = ['gl', 'webgpu'], size = '1920x1080', only = null, frames = 240;
const cmds = [];
for (let i = 0; i < args.length; i++) {
  const a = args[i];
  if (a === '--gpu') gpus = args[++i] === 'both' ? ['gl', 'webgpu'] : [args[i]];
  else if (a === '--size') size = args[++i];
  else if (a === '--areas') only = args[++i].split(',');
  else if (a === '--frames') frames = +args[++i];
  else if (a === '--cmd') cmds.push(args[++i]);
  else pos.push(a);
}
const [cart, outDir] = pos;
if (!cart || !outDir) { console.error('usage: look-areas.mjs <cart.wasc> <out dir> [--gpu gl|webgpu|both] [--size WxH] [--areas a,b] [--frames n]'); process.exit(2); }
const [w, h] = size.split('x').map(Number);
mkdirSync(outDir, { recursive: true });
const unwrap = (r) => (r && typeof r === 'object' && 'reply' in r ? r.reply : r);

for (const gpu of gpus) {
  const session = `ember-look-${gpu}-${process.pid}`;
  const loaded = await call('loadMedia', { platform: 'wasmcart', path: resolve(cart), wgpu: gpu === 'webgpu', preferredSize: { width: w, height: h } }, session);
  try {
    if (gpu === 'webgpu' && loaded.gpu !== 'webgpu') throw new Error(`asked for WebGPU, runs on ${loaded.gpu}`);
    await call('wasm', { op: 'command', text: 'env ADV_NO_HUD=1' }, session);
    for (const text of cmds) await call('wasm', { op: 'command', text }, session); // (a setting to look at: 'env ADV_PROBE_AMBK=1', 'set World/Haze density 0.003')
    // the route's length: the last index is the throne
    const probe = unwrap(await call('wasm', { op: 'command', text: 'from 100000' }, session));
    const last = +(/0\.\.(\d+)/.exec(JSON.stringify(probe)) || [])[1];
    for (const [name, idx0] of Object.entries(AREAS)) {
      if (only && !only.includes(name)) continue;
      const idx = idx0 < 0 ? last + 1 + idx0 : idx0;
      const r = unwrap(await call('wasm', { op: 'command', text: `from ${idx}` }, session));
      if (r && r.error) throw new Error(`from ${idx}: ${r.error}`);
      await call('frame', { op: 'step', frames }, session, { timeoutMs: 600000 + frames * 3000 });
      const file = join(resolve(outDir), `${gpu}-${name}.png`);
      await call('frame', { op: 'screenshot', path: file }, session);
      console.log(file);
    }
    const stats = unwrap(await call('wasm', { op: 'command', text: 'stats' }, session));
    const mem = await call('wasm', { op: 'read', offset: 0, length: 1 << 16 }, session);
    const o = { gpu: loaded.gpu, size, wasmMemoryBytes: mem.wasmMemoryBytes, memPeak: stats && stats.mem_peak, memTotal: stats && stats.mem_total, mem: stats && stats.mem };
    writeFileSync(join(outDir, `${gpu}-memory.json`), JSON.stringify(o, null, 1));
    console.log(`${gpu}: wasm memory ${(o.wasmMemoryBytes / 1048576).toFixed(0)} MB, engine peak ${(o.memPeak / 1048576).toFixed(0)} MB`);
  } finally {
    await call('host', { op: 'shutdown' }, session).catch(() => {});
  }
}
