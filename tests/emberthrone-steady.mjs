// emberthrone: the camera never shakes. The auto cart's bot plays from the first shrine down the meadow road and into its
// fights (every landed blow holds the world and rumbles the pad, never the camera: DESIGN.md, Combat), and the camera's
// place (cam.pos, view.c) is read every frame in ONE romdev range (input op policy, every frame, its script keeping the
// numbers). A shake is the camera thrown back and forth: on any axis, its place less its smooth path (a quadratic fitted
// over the 11 frames round each) swinging past AMP one way, then the other, again and again: SWINGS such turns in a row,
// each within GAP frames of the last (below). A start, a stop or a turn is one or two such turns, never a train of them.
// A blow's hold (the world and the camera held still for a few ticks, game.held), a lock-on taken, dropped or moved to
// another foe and the camera's swing into or out of its framing (game.target, view.cam_lock: moves
// tests/emberthrone-lockon.mjs judges) and a jump over a metre start the path again. The run fails on a shake.
// CONTROLS, which must fail: the same frames with an 8 Hz shake 1 cm across laid over half a second of the longest
// stretch with no hold, and a 12 Hz one 6 mm across (judged by the same code); and the run again with the camera of
// 0.77.1 (ADV_PROBE_CAMRAW: held to each tick's body height and lock-on fit, which step unevenly), which shook at 30 Hz.
//   node tests/emberthrone-steady.mjs [--gpu gl|webgpu|gl,webgpu] [--frames N] [--dump]
//   node tests/emberthrone-steady.mjs --judge out/emberthrone/steady-gl.json     (a dump judged again, no romdev)
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { openCart, call, gpusArg } from './lib/romdev.mjs';

const args = process.argv.slice(2);
const opt = (k, d) => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : d; };
const FRAMES = +opt('--frames', '3600');
const DUMP = args.includes('--dump'); // the camera's places frame by frame to out/emberthrone/steady-<gpu>.json
// A shake: four whole swings back and forth (SWINGS turns), each back within 5 frames (6 Hz or more). A figure's camera
// follows a body that starts, stops and turns at once (each a kink in the path: one or two turns), and the lock-on camera
// steering round a crossing foe turns every 8 to 12 frames; neither is a train of 8 quick turns (Erosion's rolling
// ball, with no such kinks, uses 5 and 8)
const AMP = 0.002, SWINGS = 8, GAP = 5;

// each point: the camera's place, the count of ticks the world was held (game.held), the foe locked on (game.target) and
// whether the camera is easing into or out of the lock-on framing (view.cam_lock between 2% and 98%)
// the frames that start the path again (the judge leaves out every window over one)
const CUTS = `(pts) => {
  const cut = new Set();
  for (let i = 1; i < pts.length; i++) if (Math.hypot(...[0, 1, 2].map((k) => pts[i][k] - pts[i - 1][k])) > 1 || pts[i][3] !== pts[i - 1][3] || pts[i][4] !== pts[i - 1][4] || pts[i][5]) cut.add(i);
  return cut;
}`;
// the judge (its source runs inside the policy too, where there is no I/O)
const JUDGE = `(pts) => {
  const H = 5, out = { frames: pts.length, longest: 0, at: 0, axis: -1, peak: 0 };
  // (a frame where the camera jumps, the bot sent on, starts the path again; so does a blow's hold, the whole world and the
  // camera held still for a few ticks by design and let go: a stop and a start, never a swing back and forth)
  const cut = cuts(pts);
  for (let k = 0; k < 3; k++) {
    const r = new Array(pts.length).fill(0);
    for (let i = H; i < pts.length - H; i++) {
      let broken = false;
      for (let j = i - H + 1; j <= i + H; j++) if (cut.has(j)) broken = true;
      if (broken) continue;
      // the quadratic least-squares fit at the middle of 11 frames (Savitzky-Golay): its value there
      const w = [-36, 9, 44, 69, 84, 89, 84, 69, 44, 9, -36];
      let s = 0;
      for (let j = -H; j <= H; j++) s += w[j + H] * pts[i + j][k];
      r[i] = pts[i][k] - s / 429;
    }
    // the turns of the swing: each extreme of r past AMP, its sign
    const turns = [];
    for (let i = 1; i < r.length - 1; i++) {
      out.peak = Math.max(out.peak, Math.abs(r[i]));
      if (Math.abs(r[i]) < ${AMP}) continue;
      if ((r[i] >= r[i - 1] && r[i] > r[i + 1]) || (r[i] <= r[i - 1] && r[i] < r[i + 1])) turns.push([i, Math.sign(r[i]), Math.abs(r[i])]);
    }
    let run = 1;
    for (let n = 1; n < turns.length; n++) {
      if (turns[n][1] !== turns[n - 1][1] && turns[n][0] - turns[n - 1][0] <= ${GAP}) run++;
      else run = 1;
      if (run > out.longest) out.longest = run, out.at = turns[n][0], out.axis = k;
    }
  }
  out.peak = +(out.peak * 1000).toFixed(2);
  out.shakes = out.longest >= ${SWINGS};
  return out;
}`;
// the controls' shake: half a second of it laid over the longest stretch with no cut, so the judge sees all of it
const SHAKEN = `(pts, hz, across) => {
  const cut = cuts(pts);
  let best = 0, len = 0, run = 0, start = 0;
  for (let i = 1; i < pts.length; i++) { if (cut.has(i)) run = 0, start = i; else if (++run > len) len = run, best = start; }
  const from = best + Math.max(0, Math.floor((len - 30) / 2));
  return pts.map((p, i) => {
    const k = i - from;
    if (k < 0 || k > 30) return p;
    const s = across / 2 * Math.sin(2 * Math.PI * hz * k / 60);
    return [p[0] + s, p[1] + s * 0.5, p[2] - s * 0.7, p[3], p[4], p[5]];
  });
}`;
const verdicts = (P) => `{ run: judge(${P}), control8: judge(shaken(${P}, 8, 0.01)), control12: judge(shaken(${P}, 12, 0.006)) }`;
const SCRIPT = `(() => {
  const P = [], Q = [], cuts = ${CUTS}, judge = ${JUDGE}, shaken = ${SHAKEN};
  return (f, h, t) => {
    const c = f['cam.pos'];
    if (Array.isArray(c)) P.push([...c.map(Number), +f['game.held'], +f['game.target'], +f['view.cam_lock'] > 0.02 && +f['view.cam_lock'] < 0.98 ? 1 : 0]);
    if (${DUMP}) Q.push([f['player.x'], f['player.z'], f['view.cam_dist'], f['view.cam_want'], f['view.cam_clip_t'], f['view.cam_lock']]);
    if (t.frame + 1 >= ${FRAMES}) return { stop: true, result: { ...(${DUMP} ? { cam: P, player: Q } : {}), ...${verdicts('P')} } };
    return {};
  };
})()`;

/** what one run's verdicts say; false when anything fails */
function report(gpu, res, extra = '') {
  let ok = true;
  const r = res.run;
  const pass = !r.shakes && r.frames > FRAMES * 0.9;
  console.log(`${pass ? 'ok  ' : 'FAIL'} ${gpu}: ${r.frames} frames${extra}: the camera ${r.shakes ? 'SHAKES' : 'holds steady'} (the longest train of swings past ${AMP * 1000} mm ${r.longest}, at frame ${r.at}, the largest swing off its path ${r.peak} mm)${r.frames > FRAMES * 0.9 ? '' : ', too few frames read'}`);
  if (!pass) ok = false;
  for (const [name, c] of [['8 Hz 1 cm across', res.control8], ['12 Hz 6 mm across', res.control12]]) {
    console.log(`${c.shakes ? 'ok  ' : 'FAIL'} ${gpu}: CONTROL ${name}: a train of ${c.longest} swings (largest ${c.peak} mm) ${c.shakes ? 'caught' : 'NOT caught'}`);
    if (!c.shakes) ok = false;
  }
  return ok;
}

let fail = 0;
if (args.includes('--judge')) {
  const d = JSON.parse(readFileSync(opt('--judge'), 'utf8'));
  const cuts = eval(CUTS), judge = eval(JUDGE), shaken = eval(SHAKEN); // eslint-disable-line no-eval
  if (!report('dump', eval(`(${verdicts('d.cam')})`))) fail = 1; // eslint-disable-line no-eval
  process.exit(fail);
}
// one run of the journey: the policy's verdicts and where the bot got to; raw: the camera of 0.77.1 (ADV_PROBE_CAMRAW, held
// to each tick's body height and lock-on fit), the control that must shake
async function journey(gpu, raw) {
  // (a deterministic load, the fixed 60 Hz step: on the host's real clock the frames' uneven lengths move the camera
  // unevenly frame to frame, the host's pacing and not the camera's)
  const h = await openCart('emberthrone_auto', { gpu, seed: 1, tag: `steady-${gpu}${raw ? '-raw' : ''}`, load: raw ? { firstCommand: 'env ADV_PROBE_CAMRAW=1' } : {} });
  try {
    await h.step(300);
    const r = await call('input', { op: 'policy', script: SCRIPT, every: 1, delay: 1, maxFrames: FRAMES, fields: ['cam.pos', 'game.held', 'game.target', 'view.cam_lock', 'game.route', 'game.kills', ...(DUMP ? ['player.x', 'player.z', 'view.cam_dist', 'view.cam_want', 'view.cam_clip_t', 'view.cam_lock'] : [])] }, h.session, { timeoutMs: 1800000 });
    const res = r && r.result;
    if (!res) throw new Error(`the policy returned no result: ${JSON.stringify(r).slice(0, 400)}`);
    const st = await h.state();
    if (DUMP && !raw) {
      mkdirSync('out/emberthrone', { recursive: true });
      writeFileSync(`out/emberthrone/steady-${gpu}.json`, JSON.stringify({ cam: res.cam, player: res.player }));
      console.log(`wrote out/emberthrone/steady-${gpu}.json (${res.cam ? res.cam.length : 0} frames)`);
    }
    return { res, where: `, the bot at route point ${st['game.route']} with ${st['game.kills']} foes down` };
  } finally {
    await h.close();
  }
}
const gpus = gpusArg(process.argv);
for (const gpu of gpus) {
  try {
    const { res, where } = await journey(gpu, false);
    if (!report(gpu, res, where)) fail = 1;
  } catch (e) {
    console.log(`${gpu}: FAILED ${e.message}`);
    fail = 1;
  }
}
// the third control: the camera as 0.77.1 drew it (on the first GPU asked for) must shake
try {
  const { res, where } = await journey(gpus[0], true);
  const r = res.run;
  console.log(`${r.shakes ? 'ok  ' : 'FAIL'} ${gpus[0]}: CONTROL the camera of 0.77.1 (ADV_PROBE_CAMRAW)${where}: a train of ${r.longest} swings at frame ${r.at} ${r.shakes ? 'caught' : 'NOT caught'}`);
  if (!r.shakes) fail = 1;
} catch (e) {
  console.log(`${gpus[0]}: CONTROL FAILED ${e.message}`);
  fail = 1;
}
process.exit(fail);
