// erosion: the same frames of two builds side by side (a look review of a rendering change). Each cart is loaded
// deterministically (the same seed and step), the bot rolls Ember Slot, and a shot is taken at each of AT frames in
// ONE range; then each pair is compared: the mean and the 99.9th percentile of the per-pixel difference (0-255, the
// largest channel), over the whole frame and over the ball's box (the ball found from its debug field, projected with
// the camera's), and a side-by-side PNG (A | B | the difference times 4) is written for looking at. Both builds' frames must also
// be the canyon's colour (tests/lib/erosion-colour.mjs: a build can match another and both be wrong, as 0.76.1's side by
// sides matched while a player's canyon was black and white), with A turned into that black and white as the control.
//   node tests/erosion-compare.mjs <cartA.wasc> <cartB.wasc> <out dir> [--gpu gl|webgpu] [--at 700,1100,...]
//                                  [--env-a EROSION_X=...] [--env-b ...]
import { mkdirSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { call } from './lib/romdev.mjs';
import { readPng, writePng } from './lib/png.mjs';
import { judge, blackAndWhite } from './lib/erosion-colour.mjs';

const args = process.argv.slice(2);
const opt = (k, d) => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : d; };
const [cartA, cartB, outDir] = args.filter((a, i) => !a.startsWith('--') && !(i > 0 && args[i - 1].startsWith('--')));
const gpu = opt('--gpu', 'webgpu');
const AT = opt('--at', '700,1000,1300,1600,1900,2200,2500,2800').split(',').map(Number);
const out = resolve(outDir);
mkdirSync(out, { recursive: true });

async function shots(cart, tag, env) {
  const session = `ero-compare-${tag}-${process.pid}`;
  const loaded = await call('loadMedia', { platform: 'wasmcart', path: resolve(cart), wgpu: gpu === 'webgpu', gpuPower: 'low-power', deterministicSeed: 1,
    deterministicStepMs: 1000 / 60, ...(env ? { firstCommand: `env ${env}` } : {}) }, session);
  if (loaded.gpu !== gpu) throw new Error(`${cart} runs on ${loaded.gpu}`);
  try {
    const looks = AT.map((f) => ({ frame: f - 1, shot: join(out, `${tag}-${gpu}-${f}.png`), fields: ['cam.pos', 'ball.pos', 'ball.speed'] }));
    const r = await call('frame', { op: 'step', frames: Math.max(...AT), looks }, session, { timeoutMs: 1800000 });
    return r.lookResults;
  } finally { await call('host', { op: 'shutdown' }, session).catch(() => {}); }
}

const a = await shots(cartA, 'a', opt('--env-a', '')), b = await shots(cartB, 'b', opt('--env-b', ''));
const rows = [];
let colourFail = 0;
for (let k = 0; k < AT.length; k++) {
  const pa = readPng(join(out, `a-${gpu}-${AT[k]}.png`)), pb = readPng(join(out, `b-${gpu}-${AT[k]}.png`));
  const { w, h } = pa, diffs = [];
  // the side by side at full size: A | B | the difference times 4
  const side = Buffer.alloc(w * 3 * h * 3);
  for (let y = 0; y < h; y++)
    for (let x = 0; x < w; x++) {
      const i = (y * w + x) * 3;
      let d = 0;
      for (let c = 0; c < 3; c++) d = Math.max(d, Math.abs(pa.rgb[i + c] - pb.rgb[i + c]));
      diffs.push(d);
      for (let c = 0; c < 3; c++) {
        side[(y * w * 3 + x) * 3 + c] = pa.rgb[i + c];
        side[(y * w * 3 + w + x) * 3 + c] = pb.rgb[i + c];
        side[(y * w * 3 + 2 * w + x) * 3 + c] = Math.min(255, d * 4);
      }
    }
  writePng(join(out, `side-${gpu}-${AT[k]}.png`), w * 3, h, side);
  // the canyon's colour in both (a build can match another and both be wrong), and the control: A in 0.76.1's black and white
  for (const [tag, p] of [['A', pa], ['B', pb]]) {
    const j = judge(p.rgb, w * h);
    console.log(`${j.ok ? 'ok  ' : 'FAIL'} colour ${tag} frame ${AT[k]}: ${j.text}`);
    if (!j.ok) colourFail++;
  }
  const ctl = judge(blackAndWhite(pa.rgb, w * h), w * h);
  if (ctl.ok) { console.log(`CONTROL PASSED (a failure): frame ${AT[k]} as 0.76.1's black and white: ${ctl.text}`); colourFail++; }
  else console.log(`ok   control fails as it must: frame ${AT[k]} as 0.76.1's black and white: ${ctl.text}`);
  const sorted = diffs.slice().sort((x, y) => x - y);
  const fa = a[k].fields || {}, fb = b[k].fields || {};
  const same = JSON.stringify(fa['ball.pos']) === JSON.stringify(fb['ball.pos']);
  rows.push({ frame: AT[k], mean: +(diffs.reduce((s, x) => s + x, 0) / diffs.length).toFixed(2), p999: sorted[Math.floor(sorted.length * 0.999)],
    over16: +(diffs.filter((x) => x > 16).length / diffs.length * 100).toFixed(3), sameBall: same, ball: fa['ball.pos'], speed: fa['ball.speed'] });
}
for (const r of rows) console.log(`frame ${r.frame}: diff mean ${r.mean}, 99.9% ${r.p999}, ${r.over16}% of pixels over 16; ball ${r.sameBall ? 'at the same place' : 'MOVED'} (speed ${(+r.speed || 0).toFixed(2)})`);
writeFileSync(join(out, `compare-${gpu}.json`), JSON.stringify(rows, null, 1));
process.exit(colourFail ? 1 : 0);
