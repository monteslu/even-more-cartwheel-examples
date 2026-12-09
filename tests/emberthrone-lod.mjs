// emberthrone figure detail gate: the figures' detail levels are picked for the shown figures only (view_lod in
// games/emberthrone/view.c; a hidden one the tick it is shown again), and the picture is the one every figure picked
// every frame gave. The pick brings every bone of a figure up to date, and most figures are hidden (out of range).
// emberthrone_auto on romdev, a deterministic load, the bot placed along the route ('from <point>') and run through
// the areas named: both ways of picking, the same frames.
//   picks    the figures picked over the run (debug field view.lod_picks), this build's way and every figure every
//            frame (ADV_PROBE_LOD_ALL=1)
//   frames   SHOTS frames STEP apart over the run, compared to the bit between the two
// Held: every frame the same to the bit, and fewer picks this build's way.
// Control, which must fail: the frames compare on two frames of one run (the camera moves: they must differ). The
// pick counts are the probe's own control: were the request not read, both runs would count the same.
// Run: node tests/emberthrone-lod.mjs [--gpu gl|webgpu] [--areas 1,28,61,12] [--out dir]
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { openCart } from './lib/romdev.mjs';
import { readPng } from './lib/png.mjs';

const arg = (n, d) => { const i = process.argv.indexOf(n); return i > 0 ? process.argv[i + 1] : d; };
const gpu = arg('--gpu', 'gl');
const AREAS = arg('--areas', '1,28,61,12').split(',').map(Number);
const OUT = resolve(arg('--out', 'out/emberthrone/lod'));
const WARM = 240, SHOTS = 6, STEP = 40;
mkdirSync(OUT, { recursive: true });

// (both runs get an env request with the load, so their frames line up: a request takes a frame)
async function run(route, all) {
  const h = await openCart('emberthrone_auto', { gpu, seed: 1, tag: `lod-${gpu}-${route}-${all ? 'all' : 'shown'}`, load: { firstCommand: `env ${all ? 'ADV_PROBE_LOD_ALL=1' : 'ADV_PROBE_LOD_SHOWN=1'} -- test_run` } });
  try {
    for (const c of ['quality high', `from ${route}`]) await h.command(c);
    await h.step(WARM);
    const p0 = (await h.state())['view.lod_picks'];
    const files = [];
    for (let i = 0; i < SHOTS; i++) {
      await h.step(STEP);
      const f = join(OUT, `${gpu}-${route}-${all ? 'all' : 'shown'}-${i}.png`);
      await h.shot(f);
      files.push(f);
    }
    const st = await h.state();
    return { files, picks: st['view.lod_picks'] - p0, rigs: st['view.rigs'], region: st['game.region'] };
  } finally { await h.close(); }
}
function differ(a, b) {
  const A = readPng(a), B = readPng(b);
  if (A.w !== B.w || A.h !== B.h) return -1;
  let n = 0;
  for (let i = 0; i < A.rgb.length; i += 3) if (A.rgb[i] !== B.rgb[i] || A.rgb[i + 1] !== B.rgb[i + 1] || A.rgb[i + 2] !== B.rgb[i + 2]) n++;
  return n;
}
let bad = 0;
const say = (good, what) => { if (!good) bad++; console.log(`${good ? 'ok  ' : 'FAIL'} ${what}`); };
let first = true;
for (const route of AREAS) {
  const shown = await run(route, false), all = await run(route, true);
  const d = shown.files.map((f, i) => differ(f, all.files[i]));
  say(d.every((x) => x === 0), `${gpu} route point ${route} (region ${shown.region}, ${shown.rigs} figures made): ${SHOTS} frames against every figure picked every frame: ${d.every((x) => x === 0) ? 'the same to the bit' : `pixels that differ ${d.join(', ')}`}`);
  say(shown.picks > 0 && shown.picks < all.picks, `${gpu} route point ${route}: ${shown.picks} picks over ${SHOTS * STEP} frames, ${all.picks} with every figure every frame`);
  if (first) {
    first = false;
    const c = differ(shown.files[0], shown.files[SHOTS - 1]);
    say(c > 0, `${gpu} control (two frames of one run) differs as it must: ${c} pixels`);
  }
}
process.exit(bad ? 1 : 0);
