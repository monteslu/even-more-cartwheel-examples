#!/usr/bin/env node
// look-chars.mjs: the cast close up on romdev (tools/capture-chars.sh's views, on the shared server instead of a GPU
// lane): each figure at the game camera's distance, at a portrait's and full length, from the bot's run (`from` puts
// it where that figure is; the art camera, ADV_CAM_*, frames the nearest of that kind). The art camera is read once a
// run, so each view is its own host. Optional frame bursts: --burst N writes N frames 4 ticks apart from the game view.
//
//   node games/emberthrone/tools/look-chars.mjs <cart.wasc> <out dir> [--gpu gl|webgpu|both] [--only wayfarer,brute]
//        [--views game,portrait,body] [--burst 12] [--cmd "<request>"]... [--missing <file>]
//
// Writes <out dir>/<gpu>-<name>-<view>.png (and -<view>-b<k>.png for a burst).
import { mkdirSync, writeFileSync } from 'node:fs';
import { resolve, join } from 'node:path';
import { call } from '../../../tests/lib/romdev.mjs';

// name: kind, route index (below 0: from the route's end, the throne -1), frames to run there, the height looked at (m), the game view's yaw (0 behind, 3.14 in front)
const CAST = {
  wayfarer: [0, 1, 150, 1.45, 0.6], warden: [1, 1, 150, 1.5, 0.6], raider: [2, 6, 400, 1.45, 3.0], brute: [3, 6, 520, 1.9, 3.0],
  lancer: [4, 20, 330, 1.55, 3.0], thornwarden: [5, 12, 520, 2.6, 3.0], tidecaller: [6, 22, 520, 2.4, 3.0], emberking: [7, -1, 520, 3.0, 3.0],
};
const args = process.argv.slice(2);
const pos = [];
let gpus = ['gl'], only = null, views = ['game', 'portrait', 'body'], burst = 0, missingOut = null;
const missing = new Set();
const cmds = [];
for (let i = 0; i < args.length; i++) {
  const a = args[i];
  if (a === '--gpu') gpus = args[++i] === 'both' ? ['gl', 'webgpu'] : [args[i]];
  else if (a === '--only') only = args[++i].split(',');
  else if (a === '--views') views = args[++i].split(',');
  else if (a === '--burst') burst = +args[++i];
  else if (a === '--cmd') cmds.push(args[++i]);
  else if (a === '--missing') missingOut = args[++i];
  else pos.push(a);
}
const [cart, outDir] = pos;
if (!cart || !outDir) { console.error('usage: look-chars.mjs <cart.wasc> <out dir> [--gpu gl|webgpu|both] [--only a,b] [--views game,portrait,body] [--burst n]'); process.exit(2); }
mkdirSync(outDir, { recursive: true });
const unwrap = (r) => (r && typeof r === 'object' && 'reply' in r ? r.reply : r);

for (const gpu of gpus)
  for (const [name, [kind, from, frames, h, gy]] of Object.entries(CAST)) {
    if (only && !only.includes(name)) continue;
    const sc = h / 1.5;
    const V = { game: [5.6 * sc, -0.26, gy, 1.0 * sc], portrait: [1.25 * sc, -0.06, 3.3, h], body: [3.2 * sc, -0.12, 2.7, 0.95 * sc] };
    for (const view of views) {
      const [dist, pitch, yaw, ch] = V[view];
      const session = `ember-chars-${gpu}-${name}-${view}-${process.pid}`;
      const loaded = await call('loadMedia', { platform: 'wasmcart', path: resolve(cart), wgpu: gpu === 'webgpu', preferredSize: { width: 1920, height: 1080 } }, session);
      try {
        if (gpu === 'webgpu' && loaded.gpu !== 'webgpu') throw new Error(`asked for WebGPU, runs on ${loaded.gpu}`);
        for (const e of ['ADV_NO_HUD=1', 'ADV_GOD=1', `ADV_CAM_KIND=${kind}`, `ADV_CAM_DIST=${dist.toFixed(2)}`, `ADV_CAM_PITCH=${pitch}`, `ADV_CAM_YAW=${yaw}`, `ADV_CAM_H=${ch.toFixed(2)}`])
          await call('wasm', { op: 'command', text: `env ${e}` }, session);
        for (const text of cmds) await call('wasm', { op: 'command', text }, session);
        let idx = from;
        if (from < 0) { // the route's length: the last index is the throne
          const probe = unwrap(await call('wasm', { op: 'command', text: 'from 100000' }, session));
          idx = +(/0\.\.(\d+)/.exec(JSON.stringify(probe)) || [])[1] + 1 + from;
        }
        const r = unwrap(await call('wasm', { op: 'command', text: `from ${idx}` }, session));
        if (r && r.error) throw new Error(`from ${from}: ${r.error}`);
        await call('frame', { op: 'step', frames }, session, { timeoutMs: 600000 + frames * 3000 });
        const file = join(resolve(outDir), `${gpu}-${name}-${view}.png`);
        await call('frame', { op: 'screenshot', path: file }, session);
        console.log(file);
        if (view === 'game' && burst) { // one ranged call: a shot every 4 ticks
          const looks = Array.from({ length: burst }, (_, k) => ({ frame: 4 * (k + 1), shot: join(resolve(outDir), `${gpu}-${name}-${view}-b${k}.png`) }));
          await call('frame', { op: 'step', frames: 4 * burst + 1, looks }, session, { timeoutMs: 600000 });
        }
        if (missingOut) { // the draw states the program table lacks (the pipeline request), for programs.mjs --table --missing
          const p = unwrap(await call('wasm', { op: 'command', text: 'pipeline' }, session));
          for (const st of String(p && p.missing_states || '').split('\n').map((l) => l.trim()).filter(Boolean)) missing.add(st);
        }
      } finally {
        await call('host', { op: 'shutdown' }, session).catch(() => {});
      }
    }
  }
if (missingOut) { writeFileSync(missingOut, [...missing].join('\n') + (missing.size ? '\n' : '')); console.log(`${missing.size} missing state(s) -> ${missingOut}`); }
