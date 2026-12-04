// erosion perf: the auto cart's bot rolling Ember Slot at 1920x1080 through romdev's frame({op:'timing'}), GL and
// WebGPU, with the pipeline's pass timers. 600 frames of warmup (the course built, the count, the bot rolling), then
// FRAMES measured frames in 120-frame windows. Prints the GPU time per frame (mean, p50, p95, max) and, with a timing
// scale set for the backend (CW_GPU_TIMING_SCALE_GL / _WEBGPU), the same scaled to the reference GPU; the passes'
// shares of the last window; the draw and triangle counts. The bound (BOUND, in reference-GPU ms) is the p95 frame.
// A run romdev reports as noisy is run again, up to three times.
// Controls, which must fail: GL at 3840x2160 (four times the pixels) and WebGPU against an impossible 1 ms.
//   node tests/erosion-perf.mjs [--cart build/cart-wgpu/carts/erosion_auto.wasc] [--gpu gl,webgpu] [--frames 1200]
//                               [--json out.json] [--no-controls] [--bound 8.33]
import { existsSync, mkdirSync, writeFileSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const ENGINE = resolve(process.env.CW_ENGINE_DIR || join(ROOT, 'deps/cartwheel-engine'));
const { romdevTiming } = await import(pathToFileURL(join(ENGINE, 'tools/lib/romdev-timing.mjs')).href);
const argv = process.argv.slice(2);
const opt = (k, d) => (argv.includes('--' + k) ? argv[argv.indexOf('--' + k) + 1] : d);
const CART = resolve(opt('cart', join(ROOT, 'build/cart-wgpu/carts/erosion_auto.wasc')));
if (!existsSync(CART)) { console.error(`no cart ${CART} (RELEASE=1 scripts/build.sh erosion_auto)`); process.exit(2); }
const GPUS = opt('gpu', 'gl,webgpu').split(',');
const ENV = opt('env', ''), LABEL = opt('label', '');
const FRAMES = +opt('frames', '1200'), BOUND = +opt('bound', '8.33');
const FIELDS = ['ball.speed', 'render.draw_calls', 'game.screen', 'view.triangles', 'render.skipped', 'cw.three.missing', 'cw.gpu.errors', 'dev.tris'];
const label = (gpu) => (gpu === 'gl' ? 'GL' : 'WebGPU');
const f2 = (x) => (typeof x === 'number' ? x.toFixed(2) : '?');

async function run(gpu, size) {
  let t;
  for (let tries = 0; tries < 3; tries++) {
    t = await romdevTiming({ cart: CART, gpu, ...(ENV ? { firstCommand: ENV.includes("=") ? `env ${ENV}` : `env EROSION_X=${ENV}` } : {}), warmup: 600, frames: FRAMES, window: 120, passTimers: true, debugFields: FIELDS,
      ...(size ? { seed: null, preferredSize: size } : {}) });
    if (!t.contention || !t.contention.noisy) break;
    console.log(`     (noisy, run again: ${t.contention.reasons.join('; ')})`);
  }
  return t;
}

function passes(t) {
  const last = t.passTimers && t.passTimers.at(-1);
  if (!last) return '';
  const ps = last.passes || {}, list = Array.isArray(ps) ? ps : Object.entries(ps).map(([name, v]) => ({ name, ...(typeof v === 'object' ? v : { gpuMs: v }) }));
  list.sort((a, b) => (b.gpuMs || 0) - (a.gpuMs || 0));
  for (let i = list.length - 1; i >= 0; i--) if (!(list[i].gpuMs > 0)) list.splice(i, 1);
  return `total ${f2(last.totalGpuMs)}: ` + list.map((p) => `${p.name} ${f2(p.gpuMs)}`).join(', ');
}

const out = { cart: CART, lane: process.env.CW_GPU_TIMING_LANE || null, runs: {} };
let bad = 0;
const report = (name, t, bound, mustFail) => {
  const g = t.gpuMs || {}, s = t.scaledMs;
  const p95 = s ? s.p95 : g.p95;
  const within = !(t.contention && t.contention.noisy) && p95 > 0 && p95 <= bound;
  const line = `${name}: GPU mean ${f2(g.mean)} p50 ${f2(g.p50)} p95 ${f2(g.p95)} max ${f2(g.max)} ms raw` +
    (s ? `; scaled mean ${f2(s.mean)} p95 ${f2(s.p95)} max ${f2(s.max)} ms` : t.scaleNote ? ` (${t.scaleNote})` : '') +
    `; draws ${t.fields && t.fields['render.draw_calls'] ? t.fields['render.draw_calls'].mean.toFixed(0) : '?'}, tris ${t.fields && t.fields['view.triangles'] ? t.fields['view.triangles'].last : '?'}; CPU ${t.cpuMs ? f2(t.cpuMs.mean) + ' mean ' + f2(t.cpuMs.p95) + ' p95' : '?'} ms; bound ${bound} p95`;
  if (mustFail) { if (within) { console.log('CONTROL PASSED (a failure): ' + line); bad++; } else console.log('ok   control fails as it must: ' + line); }
  else {
    console.log((within ? 'ok   ' : 'FAIL ') + line);
    console.log('     passes: ' + passes(t));
    console.log('     windows (mean/max GPU ms): ' + (t.windows || []).map((w) => `${f2(w.gpuMs)}/${f2(w.gpuMaxMs)}`).join(' '));
    if (t.gpu && t.gpu.clockMhz) console.log(`     GPU clock ${t.gpu.clockMhz.min}-${t.gpu.clockMhz.max} MHz, mean ${Math.round(t.gpu.clockMhz.mean)}`);
    if (!within) bad++;
  }
};
const SIZE = opt('size', '') ? (([w, h]) => ({ width: +w, height: +h }))(opt('size').split('x')) : null;
for (const gpu of GPUS) {
  const t = await run(gpu, SIZE);
  out.runs[gpu] = t;
  report(`Ember Slot ${label(gpu)} ${SIZE ? SIZE.width + 'x' + SIZE.height : '1920x1080'}${ENV ? ' [' + ENV + ']' : ''}`, t, BOUND);
}
if (!argv.includes('--no-controls')) {
  if (GPUS.includes('gl')) report('GL at 3840x2160 (control)', await run('gl', { width: 3840, height: 2160 }), BOUND, true);
  if (out.runs.webgpu) report('WebGPU against 1 ms (control)', out.runs.webgpu, 1, true);
}
const json = opt('json', join(ROOT, 'out/gate/erosion-perf.json'));
mkdirSync(dirname(json), { recursive: true });
writeFileSync(json, JSON.stringify(out, null, 1));
console.log('wrote ' + json);
process.exit(bad ? 1 : 0);
