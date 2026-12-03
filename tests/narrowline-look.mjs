// narrowline: frames of the dual cart from the game camera through romdev, on GL and WebGPU, for the look review.
// Ranges only: each leg is one load, a few frame steps of hundreds of frames, a few reads and screenshots.
//   node tests/narrowline-look.mjs <out dir> [--gpu gl|webgpu|gl,webgpu] [--app narrowline_auto] [--at t,t,...]
// For each GPU: the start line after the count (the bot rolling), then the ball set down at each --at distance and
// rolled on by the bot for four seconds. Prints the triangles drawn, the run's screen, clock and distance, the frame's
// missing program states and GPU errors; fails on a missing state, a GPU error or a ball that never moved.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { openCart, gpusArg } from './lib/romdev.mjs';

const args = process.argv.slice(2);
const out = resolve(args.find((a) => !a.startsWith('--') && !/^(gl|webgpu|narrowline)/.test(a)) || 'out/narrowline');
const opt = (k, d) => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : d; };
const app = opt('--app', 'narrowline_auto');
const ats = opt('--at', '40,95,150').split(',').map(Number);
mkdirSync(out, { recursive: true });
let fail = 0;
for (const gpu of gpusArg(args)) {
  const h = await openCart(app, { gpu, seed: null, tag: `look-${gpu}` });
  try {
    await h.step(900);
    const st = await h.state();
    const pick = (k) => st[k];
    console.log(`${gpu}: tris ${pick('view.triangles')}, screen ${pick('game.screen')} clock ${pick('game.clock')} along ${pick('game.progress')} m speed ${pick('ball.speed')}`);
    const miss = st['cw.three.missing_states'], gerr = st['cw.gpu.errors'];
    if (miss && String(miss).trim()) { console.log(`${gpu}: MISSING STATES ${miss}`); fail = 1; }
    if (gerr) { console.log(`${gpu}: GPU ERRORS ${gerr}`); fail = 1; }
    if (!(pick('game.progress') > 2)) { console.log(`${gpu}: the ball did not roll (along ${pick('game.progress')} m)`); fail = 1; }
    await h.shot(join(out, `${app}-${gpu}-start.png`));
    for (const t of ats) {
      await h.command(`place ${t}`);
      await h.step(240);
      const s2 = await h.state();
      console.log(`${gpu}: at ${t}: along ${s2['game.progress']} m speed ${s2['ball.speed']} cam ${s2['cam.pos']}`);
      await h.shot(join(out, `${app}-${gpu}-t${t}.png`));
    }
  } catch (e) {
    console.log(`${gpu}: FAILED ${e.message}`);
    fail = 1;
  } finally {
    await h.close();
  }
}
process.exit(fail);
