// erosion: a run of the game through romdev, ranges only, on one GPU (default WebGPU).
//   1. the game cart as a player meets it: the title (his walk behind it), south for Play, the course list, south to
//      roll; the count; then a newcomer's policy (input op policy: the left stick held forward, the camera left to
//      follow, the brake in the sharpest turns it hits), checked to come round the whole loop through every
//      checkpoint to the finish card within the budget; frames of each screen
//   2. the auto cart's bot: the same, its own bot (a run must finish)
//   node tests/erosion-run.mjs <out dir> [--gpu webgpu|gl] [--budget frames]
import { mkdirSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { openCart, call } from './lib/romdev.mjs';

const args = process.argv.slice(2);
const opt = (k, d) => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : d; };
const out = resolve(args.find((a) => !a.startsWith('--') && !/^(gl|webgpu|\d+)$/.test(a)) || 'out/erosion/run');
const gpu = opt('--gpu', 'webgpu'), budget = +opt('--budget', '7200');
mkdirSync(out, { recursive: true });
let fail = 0;
const report = {};

// a press of a pad button, then `after` frames with the pad at rest: one sequence
const press = (h, button, after) => call('input', { op: 'sequence', steps: [{ input: { ports: [{ [button]: true }] }, frames: 4 }, { input: { ports: [{}] }, frames: after }] }, h.session);
async function fields(h, names) { const st = await h.state(); const o = {}; for (const n of names) o[n] = st[n]; return o; }

// the newcomer: forward on the left stick; when the ball has been slow for a while, a little of the right stick (the
// view turned to find the way on); the brake never. What is on the screen steers it: a hole, a trench's gap,
// quicksand or a stone's shadow in the way ahead (course.ahead: how far ahead, how far to the right as the camera
// looks, how big; what the picture shows of it) and the stick goes aside of it, the way with more room
const POLICY = `(() => { const T = []; return (f, h, t) => {
  if (t.frame % 30 === 0) T.push([t.frame, +(f['ball.d'] || 0).toFixed(2), +(f['ball.u'] || 0).toFixed(2), +(f['ball.speed'] || 0).toFixed(2), f['game.falls'], f['ball.air']]);
  if (f['game.screen'] === 5 || t.frame + 8 >= ${budget}) return { stop: true, result: T };
  const s = f['ball.speed'] || 0, slow = h.filter((x) => (x['ball.speed'] || 0) < 0.6).length;
  const turn = slow >= 4 ? (Math.floor(t.look / 40) % 2 ? 0.6 : -0.6) : 0;
  const a = f['course.ahead'] || [-1, 0, 0];
  let lx = 0;
  if (a[0] >= 0 && a[0] < 9 && Math.abs(a[1]) < a[2] + 0.9) lx = a[1] > 0 ? -0.85 : 0.85;
  return { ports: [{ axes: { ly: -1, lx, rx: turn } }] };
}; })()`;

{
  const h = await openCart('erosion', { gpu, seed: null, tag: `run-${gpu}` });
  try {
    await h.step(240);
    await h.shot(join(out, `${gpu}-1-title.png`));
    // Play (the title's first item), then the course list: south on each
    await press(h, 'south', 60);
    await h.shot(join(out, `${gpu}-2-select.png`));
    report.select = await fields(h, ['game.screen', 'game.course']);
    await press(h, 'south', 90);
    await h.shot(join(out, `${gpu}-3-count.png`));
    report.count = await fields(h, ['game.screen', 'game.clock']);
    const r = await call('input', { op: 'policy', script: POLICY, every: 6, delay: 3, maxFrames: budget,
      fields: ['ball.speed', 'game.screen', 'game.progress', 'course.ahead', 'ball.d', 'ball.u', 'game.falls', 'ball.air'],
      shots: { dir: out, at: [600, 1800, 3600] } }, h.session, { timeoutMs: 1800000 });
    report.policy = { frames: r && r.framesRun, stopped: r && r.stopped, shots: r && r.shots, trace: r && r.result };
    const end = await fields(h, ['game.screen', 'game.clock', 'game.checkpoint', 'game.progress', 'game.falls', 'cw.gpu.errors', 'cw.three.missing_states']);
    report.newcomer = end;
    await h.shot(join(out, `${gpu}-4-newcomer-end.png`));
    console.log(`newcomer: ${JSON.stringify(end)}`);
    if (end['game.screen'] !== 5) { console.log('newcomer: did NOT finish'); fail = 1; }
    // (course 1 without a single fall: game.falls counts this run's falls)
    if (end['game.falls'] !== 0) { console.log(`newcomer: fell in ${end['game.falls']} time(s)`); fail = 1; }
    if (end['cw.gpu.errors']) fail = 1;
    if (end['cw.three.missing_states'] && String(end['cw.three.missing_states']).trim()) fail = 1;
  } catch (e) { console.log(`game: FAILED ${e.message}`); fail = 1; } finally { await h.close(); }
}
{
  const h = await openCart('erosion_auto', { gpu, seed: null, tag: `bot-${gpu}` });
  try {
    await h.step(300);
    await h.shot(join(out, `${gpu}-5-bot-start.png`));
    let st;
    for (let n = 0; n < Math.ceil(budget / 600); n++) {
      await h.step(600);
      st = await fields(h, ['game.screen', 'game.clock', 'game.checkpoint', 'game.progress', 'ball.speed']);
      if (n === 1) await h.shot(join(out, `${gpu}-6-bot-run.png`));
      if (st['game.screen'] === 5) break;
    }
    report.bot = st;
    await h.shot(join(out, `${gpu}-7-bot-end.png`));
    console.log(`bot: ${JSON.stringify(st)}`);
    if (st['game.screen'] !== 5) { console.log('bot: did NOT finish'); fail = 1; }
  } catch (e) { console.log(`bot: FAILED ${e.message}`); fail = 1; } finally { await h.close(); }
}
writeFileSync(join(out, `${gpu}-report.json`), JSON.stringify(report, null, 1));
process.exit(fail);
