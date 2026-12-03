// narrowline: the camera never shakes. The auto cart's bot rolls a lap of the course to the finish card, knocking off
// the walls on the way (a knock rumbles the pad, never the camera: src/main.c), and the camera's place is read every
// frame in ONE romdev range (input op policy, every frame, its script keeping the numbers). A shake is the camera
// thrown back and forth: on any axis, its place less its smooth path (a quadratic fitted over the 11 frames round each)
// swinging past AMP one way, then the other, again and again: SWINGS such turns in a row, each within GAP frames of
// the last. A bend, a knock off a wall or a stop is one or two such turns, never a train of them. The run fails on a
// shake or a lap that never finishes.
// CONTROLS, which must fail: the same frames with an 8 Hz shake 1 cm across laid over half a second of them, and a
// 12 Hz one 6 mm across (judged by the same code).
//   node tests/narrowline-steady.mjs [--gpu gl|webgpu|gl,webgpu] [--frames N] [--dump]
//   node tests/narrowline-steady.mjs --judge out/narrowline/steady-gl.json     (a dump judged again, no romdev)
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { openCart, call, gpusArg } from './lib/romdev.mjs';

const args = process.argv.slice(2);
const opt = (k, d) => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : d; };
const FRAMES = +opt('--frames', '4000');
const DUMP = args.includes('--dump'); // the camera's and the ball's places frame by frame to out/narrowline/steady-<gpu>.json
const AMP = 0.002, SWINGS = 5, GAP = 8;

// the judge (its source runs inside the policy too, where there is no I/O)
const JUDGE = `(pts) => {
  const H = 5, out = { frames: pts.length, longest: 0, at: 0, axis: -1, peak: 0 };
  // (a frame where the camera jumps, a reset to the start line, starts the path again)
  const cut = new Set();
  for (let i = 1; i < pts.length; i++) if (Math.hypot(...[0, 1, 2].map((k) => pts[i][k] - pts[i - 1][k])) > 1) cut.add(i);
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
const SHAKEN = `(pts, hz, across) => pts.map((p, i) => {
  const from = Math.floor(pts.length / 2), k = i - from;
  if (k < 0 || k > 30) return p;
  const s = across / 2 * Math.sin(2 * Math.PI * hz * k / 60);
  return [p[0] + s, p[1] + s * 0.5, p[2] - s * 0.7];
})`;
const verdicts = (P) => `{ run: judge(${P}), control8: judge(shaken(${P}, 8, 0.01)), control12: judge(shaken(${P}, 12, 0.006)) }`;
const SCRIPT = `(() => {
  const P = [], B = [], judge = ${JUDGE}, shaken = ${SHAKEN};
  return (f, h, t) => {
    const c = f['cam.pos'];
    if (Array.isArray(c)) P.push(c.map(Number));
    if (Array.isArray(f['ball.pos'])) B.push(f['ball.pos'].map(Number));
    // (to the finish: the run after it starts over from the start line)
    if (f['game.screen'] === 5 || t.frame + 1 >= ${FRAMES}) return { stop: true, result: { ...(${DUMP} ? { cam: P, ball: B } : {}), finished: f['game.screen'] === 5, ...${verdicts('P')} } };
    return {};
  };
})()`;

/** what one run's verdicts say; false when anything fails */
function report(gpu, res, extra = '') {
  let ok = true;
  const r = res.run;
  const pass = !r.shakes && res.finished !== false;
  console.log(`${pass ? 'ok  ' : 'FAIL'} ${gpu}: ${r.frames} frames${extra}: the camera ${r.shakes ? 'SHAKES' : 'holds steady'} (the longest train of swings past ${AMP * 1000} mm ${r.longest}, at frame ${r.at}, the largest swing off its path ${r.peak} mm)${res.finished === false ? ', the lap did NOT finish' : ''}`);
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
  const judge = eval(JUDGE), shaken = eval(SHAKEN); // eslint-disable-line no-eval
  if (!report('dump', eval(`(${verdicts('d.cam')})`))) fail = 1; // eslint-disable-line no-eval
  process.exit(fail);
}
for (const gpu of gpusArg(process.argv)) {
  const h = await openCart('narrowline_auto', { gpu, seed: null, tag: `steady-${gpu}` });
  try {
    await h.step(300);
    const r = await call('input', { op: 'policy', script: SCRIPT, every: 1, delay: 1, maxFrames: FRAMES, fields: ['cam.pos', 'ball.pos', 'game.screen', 'game.progress'] }, h.session, { timeoutMs: 1800000 });
    const res = r && r.result;
    if (!res) throw new Error(`the policy returned no result: ${JSON.stringify(r).slice(0, 400)}`);
    const st = await h.state();
    if (DUMP) {
      mkdirSync('out/narrowline', { recursive: true });
      writeFileSync(`out/narrowline/steady-${gpu}.json`, JSON.stringify({ cam: res.cam, ball: res.ball }));
      console.log(`wrote out/narrowline/steady-${gpu}.json (${res.cam ? res.cam.length : 0} frames)`);
    }
    if (!report(gpu, res, `, the bot ${(+st['game.progress']).toFixed(1)} m round`)) fail = 1;
  } catch (e) {
    console.log(`${gpu}: FAILED ${e.message}`);
    fail = 1;
  } finally {
    await h.close();
  }
}
process.exit(fail);
