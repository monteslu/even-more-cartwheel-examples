// erosion: frames of each course's features as a player meets them, to look at (no verdicts): for each feature the
// ball is launched a few metres before it at a run's speed (debug "launch"), the d-pad held forward, and a frame
// taken every few frames as it goes through: a short sequence a feature. Also a still of each from where it shows best.
//   node tests/erosion-fun-look.mjs <out dir> [--gpu webgpu|gl] [--course 0,1,2] [--every 6] [--kinds 1,2,3,4,5,6,7]
import { mkdirSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { openCart, call } from './lib/romdev.mjs';

const args = process.argv.slice(2);
const opt = (k, d) => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : d; };
const out = resolve(args.find((a, i) => !a.startsWith('--') && !(i > 0 && args[i - 1].startsWith('--'))) || 'out/erosion/fun-look');
const gpu = opt('--gpu', 'webgpu'), every = +opt('--every', '6'), which = opt('--course', '0,1,2').split(',').map(Number);
const kinds = new Set(opt('--kinds', '1,2,3,4,5,6,7').split(',').map(Number));
const NAMES = { 1: 'sinkhole', 2: 'trench', 3: 'kicker', 4: 'quicksand', 5: 'chute', 6: 'bank', 7: 'rockfall' };
// how far before each kind the ball starts, how fast, for how many frames, and whether the stick is held
const PLAN = { 1: [9, 3, 150, true], 2: [9, 3, 150, true], 3: [9, 5, 120, true], 4: [6, 3, 120, true], 5: [2, 4, 150, true], 6: [8, 5, 150, true], 7: [3, 0.5, 170, false] };
mkdirSync(out, { recursive: true });
const press = (h, button, after) => call('input', { op: 'sequence', steps: [{ input: { ports: [{ [button]: true }] }, frames: 4 }, { input: { ports: [{}] }, frames: after }] }, h.session);

for (const c of which) {
  const h = await openCart('erosion', { gpu, seed: null, tag: `funlook-${gpu}-${c}` });
  try {
    await h.step(240);
    await press(h, 'south', 60);
    for (let i = 0; i < c; i++) await press(h, 'right', 20);
    await press(h, 'south', 30);
    for (let n = 0; n < 12; n++) { await h.step(120); const st = await h.state(); if (st['game.screen'] >= 3) break; }
    await h.step(240);
    const fr = await h.command('features');
    const index = [];
    let k = 0;
    for (const [kind, d, u] of fr.features) {
      if (!kinds.has(kind)) continue;
      const [back, speed, frames, hold] = PLAN[kind];
      const name = `c${c}-${String(++k).padStart(2, '0')}-${NAMES[kind]}-${d.toFixed(0)}m`;
      const dir = join(out, name);
      mkdirSync(dir, { recursive: true });
      // (a rockfall: the ball waits where the stones fall)
      await h.command(kind === 7 ? `launch ${(d - back).toFixed(2)} ${speed} ${u.toFixed(2)}` : `launch ${(d - back).toFixed(2)} ${speed}`);
      // (one policy over the frames: the stick held or not, the fields kept, a frame shot every `every`)
      const at = [];
      for (let f = 2; f < frames; f += every) at.push(f);
      const script = `(() => { const R = []; return (f, h, t) => { R.push([t.frame, f['ball.speed'], f['ball.air'], f['ball.d'], f['game.falls'], f['hazard.rock'], f['ball.lift']]); if (t.frame + 1 >= ${frames}) return { stop: true, result: R }; return { ports: [{ axes: { ly: ${hold ? -1 : 0} } }] }; }; })()`;
      const r = await call('input', { op: 'policy', script, every: 1, delay: 1, maxFrames: frames + 5, fields: ['ball.speed', 'ball.air', 'ball.d', 'game.falls', 'hazard.rock', 'ball.lift'], shots: { dir, at } }, h.session, { timeoutMs: 1200000 });
      index.push({ name, kind: NAMES[kind], d, record: r && r.result, shots: r && r.shots });
    }
    writeFileSync(join(out, `c${c}-index.json`), JSON.stringify(index, null, 1));
  } catch (e) { console.log(`course ${c}: FAILED ${e.stack || e.message}`); } finally { await h.close(); }
}
console.log(`wrote ${out}`);
