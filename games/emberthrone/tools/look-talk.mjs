#!/usr/bin/env node
// look-talk.mjs: the speaking faces on romdev: a story scene started where it plays (`from` the route index, then
// `tale scene <name>`), the director's shots taken through it in one ranged call, and the faces' debug fields read after
// (tale.jaw_max: the widest a speaking face opened its jaw; tale.mouth_ok: a face has spoken).
//
//   node games/emberthrone/tools/look-talk.mjs <cart.wasc> <out dir> [--gpu gl|webgpu] [--scenes intro,thorn_intro]
//        [--shots 6] [--every 50]
//
// Writes <out dir>/<gpu>-talk-<scene>-<k>.png and prints each scene's jaw_max and mouth_ok.
import { mkdirSync } from 'node:fs';
import { resolve, join } from 'node:path';
import { call } from '../../../tests/lib/romdev.mjs';

// scene: route index to play it from (below 0: from the route's end), frames to settle there first
const SCENES = { intro: [1, 90], thorn_intro: [12, 300], tide_intro: [22, 300], king_intro: [-1, 300] };
const args = process.argv.slice(2);
const pos = [];
let gpu = 'gl', only = null, shots = 6, every = 50;
for (let i = 0; i < args.length; i++) {
  const a = args[i];
  if (a === '--gpu') gpu = args[++i];
  else if (a === '--scenes') only = args[++i].split(',');
  else if (a === '--shots') shots = +args[++i];
  else if (a === '--every') every = +args[++i];
  else pos.push(a);
}
const [cart, outDir] = pos;
if (!cart || !outDir) { console.error('usage: look-talk.mjs <cart.wasc> <out dir> [--gpu gl|webgpu] [--scenes a,b] [--shots n] [--every frames]'); process.exit(2); }
mkdirSync(outDir, { recursive: true });
const unwrap = (r) => (r && typeof r === 'object' && 'reply' in r ? r.reply : r);
for (const [scene, [from, settle]] of Object.entries(SCENES)) {
  if (only && !only.includes(scene)) continue;
  const session = `ember-chars-talk-${gpu}-${scene}-${process.pid}`;
  const loaded = await call('loadMedia', { platform: 'wasmcart', path: resolve(cart), wgpu: gpu === 'webgpu', preferredSize: { width: 1920, height: 1080 } }, session);
  try {
    if (gpu === 'webgpu' && loaded.gpu !== 'webgpu') throw new Error(`asked for WebGPU, runs on ${loaded.gpu}`);
    for (const e of ['ADV_NO_HUD=1', 'ADV_GOD=1']) await call('wasm', { op: 'command', text: `env ${e}` }, session);
    let idx = from;
    if (from < 0) {
      const probe = unwrap(await call('wasm', { op: 'command', text: 'from 100000' }, session));
      idx = +(/0\.\.(\d+)/.exec(JSON.stringify(probe)) || [])[1] + 1 + from;
    }
    await call('wasm', { op: 'command', text: `from ${idx}` }, session);
    await call('frame', { op: 'step', frames: settle }, session, { timeoutMs: 600000 });
    const r = unwrap(await call('wasm', { op: 'command', text: `tale scene ${scene}` }, session));
    if (r && r.error) throw new Error(`tale scene ${scene}: ${r.error}`);
    const looks = Array.from({ length: shots }, (_, k) => ({ frame: every * (k + 1), shot: join(resolve(outDir), `${gpu}-talk-${scene}-${k}.png`) }));
    await call('frame', { op: 'step', frames: every * shots + 1, looks }, session, { timeoutMs: 900000 });
    const jaw = await call('wasm', { op: 'read', name: 'tale.jaw_max' }, session);
    const ok = await call('wasm', { op: 'read', name: 'tale.mouth_ok' }, session);
    console.log(scene, 'jaw_max', JSON.stringify(jaw.value ?? jaw), 'mouth_ok', JSON.stringify(ok.value ?? ok));
  } finally {
    await call('host', { op: 'shutdown' }, session).catch(() => {});
  }
}
