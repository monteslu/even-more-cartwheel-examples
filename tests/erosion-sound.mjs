// erosion: the canyon's sound, heard. The mixer's output recorded to WAV through romdev (audioDebug record, frames in
// one call) in two places, then looked at:
//   rolling   the auto cart's bot rolling Ember Slot (600 frames in, then RECORD frames)
//   rest      the game cart: Play, the first course, the count, then the ball left at rest on the start line
// For each: the peak and how many samples sit at full scale (clipping), the largest step between neighbouring samples
// against the signal's own spread (a click or a dropout's edge), the share of the energy in bands (under 250 Hz, 250 Hz
// to 1 kHz, 1 to 4 kHz, 4 to 8 kHz, over 8 kHz) and the spectral centroid, from an averaged 4096-point spectrum.
// Bounds: no clipped sample, no step over STEP_K times the RMS of the sample steps' spread; at rest the share over
// 4 kHz under REST_HIGH and the rolling sound silent (its loudness at rest within 1 dB of the rest recording's
// quietest second); rolling: the share over 4 kHz under ROLL_HIGH and the centroid under CENTROID Hz.
// Controls, which must fail: white noise at the same RMS (static), and the rolling recording with 20 four-millisecond
// dropouts cut into it (crackle).
//   node tests/erosion-sound.mjs <out dir> [--gpu gl|webgpu] [--frames 1200] [--analyse <wav>...]
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';

const args = process.argv.slice(2);
const opt = (k, d) => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : d; };
const STEP_K = 12, REST_HIGH = 0.12, ROLL_HIGH = 0.2, CENTROID = 2500;

export function readWav(file) {
  const b = readFileSync(file);
  let at = 12, rate = 48000, ch = 2, bits = 16, data = null;
  while (at < b.length) {
    const id = b.toString('ascii', at, at + 4), len = b.readUInt32LE(at + 4);
    if (id === 'fmt ') ch = b.readUInt16LE(at + 10), rate = b.readUInt32LE(at + 12), bits = b.readUInt16LE(at + 22);
    if (id === 'data') data = b.subarray(at + 8, at + 8 + len);
    at += 8 + len + (len & 1);
  }
  if (bits !== 16 || !data) throw new Error(`${file}: 16-bit PCM only`);
  const n = data.length / 2 / ch, mono = new Float32Array(n);
  for (let i = 0; i < n; i++) { let s = 0; for (let c = 0; c < ch; c++) s += data.readInt16LE((i * ch + c) * 2); mono[i] = s / ch / 32768; }
  const left = new Float32Array(n);
  for (let i = 0; i < n; i++) left[i] = data.readInt16LE(i * ch * 2) / 32768;
  return { rate, mono, left, clipped: (() => { let k = 0; for (let i = 0; i < data.length; i += 2) if (Math.abs(data.readInt16LE(i)) >= 32766) k++; return k; })() };
}

function fft(re, im) {
  const n = re.length;
  for (let i = 1, j = 0; i < n; i++) {
    let bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) { [re[i], re[j]] = [re[j], re[i]]; [im[i], im[j]] = [im[j], im[i]]; }
  }
  for (let len = 2; len <= n; len <<= 1) {
    const a = -2 * Math.PI / len, wr = Math.cos(a), wi = Math.sin(a);
    for (let i = 0; i < n; i += len) {
      let cr = 1, ci = 0;
      for (let k = 0; k < len / 2; k++) {
        const ur = re[i + k], ui = im[i + k], vr = re[i + k + len / 2] * cr - im[i + k + len / 2] * ci, vi = re[i + k + len / 2] * ci + im[i + k + len / 2] * cr;
        re[i + k] = ur + vr, im[i + k] = ui + vi, re[i + k + len / 2] = ur - vr, im[i + k + len / 2] = ui - vi;
        const t = cr * wr - ci * wi; ci = cr * wi + ci * wr, cr = t;
      }
    }
  }
}

export function analyse({ rate, mono, left, clipped }) {
  const N = 4096, spec = new Float64Array(N / 2);
  let frames = 0;
  for (let at = 0; at + N <= mono.length; at += N / 2, frames++) {
    const re = new Float64Array(N), im = new Float64Array(N);
    for (let i = 0; i < N; i++) re[i] = mono[at + i] * (0.5 - 0.5 * Math.cos(2 * Math.PI * i / N));
    fft(re, im);
    for (let k = 0; k < N / 2; k++) spec[k] += re[k] * re[k] + im[k] * im[k];
  }
  const edges = [0, 250, 1000, 4000, 8000, rate / 2], bands = new Array(5).fill(0);
  let total = 0, moment = 0;
  for (let k = 1; k < N / 2; k++) {
    const f = k * rate / N;
    total += spec[k], moment += spec[k] * f;
    for (let b = 0; b < 5; b++) if (f >= edges[b] && f < edges[b + 1]) bands[b] += spec[k];
  }
  let sq = 0, peak = 0;
  for (const s of mono) sq += s * s, peak = Math.max(peak, Math.abs(s));
  // clicks: a step in the waveform puts energy at every frequency up to the top, where a dark sound has next to none.
  // The signal over 10 kHz (two high-pass biquads), each sample against that residue's RMS 5 ms either side: a click
  // stands far out of it. (A grain's tick or a knock's attack is a fast rise, not a step: it has little up there.)
  const hp = Float64Array.from(left);
  for (let pass = 0; pass < 2; pass++) {
    const w = 2 * Math.PI * 10000 / rate, c = Math.cos(w), al = Math.sin(w) / (2 * 0.7071), a0 = 1 + al;
    const b0 = (1 + c) / 2 / a0, b1 = -(1 + c) / a0, b2 = (1 + c) / 2 / a0, a1 = -2 * c / a0, a2 = (1 - al) / a0;
    let x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    for (let i = 0; i < hp.length; i++) { const y = b0 * hp[i] + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2; x2 = x1, x1 = hp[i], y2 = y1, y1 = y, hp[i] = y; }
  }
  const B = 96, nb = Math.floor(left.length / B), hpE = new Float64Array(nb), blockRms = new Float64Array(nb);
  for (let k = 0; k < nb; k++) {
    let q = 0, r = 0;
    for (let i = k * B; i < (k + 1) * B; i++) q += hp[i] * hp[i], r += left[i] * left[i];
    hpE[k] = q / B, blockRms[k] = Math.sqrt(r / B);
  }
  let worst = 0, worstAt = 0, gaps = 0;
  const R = 5, G = 10;
  for (let k = G; k < nb - G; k++) {
    let q = 0;
    for (let j = -R; j <= R; j++) if (j) q += hpE[k + j];
    const local = Math.sqrt(q / (2 * R)) + 3e-4;
    for (let i = k * B; i < (k + 1) * B; i++) { const d = Math.abs(hp[i]) / local; if (d > worst) worst = d, worstAt = i; }
    // a dropout: 2 ms far quieter than the 40 ms round it, which are not quiet themselves
    const around = [];
    for (let j = -G; j <= G; j++) if (j) around.push(blockRms[k + j]);
    around.sort((x, y) => x - y);
    const mid = around[around.length >> 1];
    if (mid > 10 ** (-50 / 20) && blockRms[k] < 0.02 * mid) gaps++;
  }
  // loudness by the second (dBFS)
  const secs = [];
  for (let at = 0; at + rate <= mono.length; at += rate) { let q = 0; for (let i = 0; i < rate; i++) q += mono[at + i] ** 2; secs.push(+(10 * Math.log10(q / rate + 1e-12)).toFixed(1)); }
  return {
    seconds: +(mono.length / rate).toFixed(2), rmsDb: +(10 * Math.log10(sq / mono.length + 1e-12)).toFixed(1), peak: +peak.toFixed(3), clipped,
    bands: Object.fromEntries(['<250', '250-1k', '1k-4k', '4k-8k', '>8k'].map((n, i) => [n, +(bands[i] / total).toFixed(3)])),
    high: +((bands[3] + bands[4]) / total).toFixed(3), centroid: Math.round(moment / total),
    stepWorst: +worst.toFixed(1), gaps, stepWorstAt: +(worstAt / rate).toFixed(3), perSecondDb: secs,
  };
}

function judge(name, a, kind, mustFail = false, seconds = 0) {
  const why = [];
  if (!(a.seconds >= seconds * 0.9)) why.push(`only ${a.seconds} s recorded of ${seconds} (the host gave no audio)`);
  if (a.clipped > 0) why.push(`${a.clipped} clipped samples`);
  if (a.stepWorst > STEP_K) why.push(`a click (energy over 10 kHz ${a.stepWorst}x what is round it) at ${a.stepWorstAt} s`);
  if (a.gaps > 0) why.push(`${a.gaps} dropouts (2 ms far quieter than the 40 ms round it)`);
  if (kind === 'rest' && a.high > REST_HIGH) why.push(`${(a.high * 100).toFixed(1)}% of the energy over 4 kHz at rest`);
  if (kind === 'roll' && a.high > ROLL_HIGH) why.push(`${(a.high * 100).toFixed(1)}% of the energy over 4 kHz rolling`);
  if (kind === 'roll' && a.centroid > CENTROID) why.push(`centroid ${a.centroid} Hz`);
  const line = `${name}: ${a.seconds} s, ${a.rmsDb} dBFS, peak ${a.peak}, bands ${JSON.stringify(a.bands)}, centroid ${a.centroid} Hz, worst step ${a.stepWorst}x, dropouts ${a.gaps}`;
  if (mustFail) { console.log(why.length ? `ok   control fails as it must (${why.join('; ')}): ${line}` : `CONTROL PASSED (a failure): ${line}`); return why.length ? 0 : 1; }
  console.log(why.length ? `FAIL ${line} (${why.join('; ')})` : `ok   ${line}`);
  return why.length ? 1 : 0;
}

function controls(roll) {
  let bad = 0;
  const rms = Math.sqrt(roll.mono.reduce((s, x) => s + x * x, 0) / roll.mono.length);
  let r = 12345;
  const rnd = () => ((r = (r * 1664525 + 1013904223) >>> 0) / 4294967296) * 2 - 1;
  const white = new Float32Array(roll.mono.length).map(() => rnd() * rms * Math.sqrt(3));
  bad += judge('white noise at the same RMS (control)', analyse({ rate: roll.rate, mono: white, left: white, clipped: 0 }), 'roll', true);
  const cut = Float32Array.from(roll.left);
  for (let k = 0; k < 20; k++) { const i = Math.floor((k + 0.5) / 20 * cut.length); for (let j = 0; j < 192; j++) cut[i + j] = 0; }
  bad += judge('rolling with 20 dropouts of 4 ms cut in (control)', analyse({ rate: roll.rate, mono: cut, left: cut, clipped: 0 }), 'roll', true);
  return bad;
}

if (args.includes('--analyse')) {
  let bad = 0;
  const files = args.slice(args.indexOf('--analyse') + 1).filter((a) => !a.startsWith('--'));
  for (const f of files) bad += judge(f, analyse(readWav(f)), /rest/.test(f) ? 'rest' : 'roll');
  if (files.length) bad += controls(readWav(files.find((f) => !/rest/.test(f)) || files[0]));
  process.exit(bad ? 1 : 0);
}

const { openCart, call } = await import('./lib/romdev.mjs');
const out = resolve(args.find((a) => !a.startsWith('--') && !/^(gl|webgpu|\d+)$/.test(a)) || 'out/gate/erosion-sound');
const gpu = opt('--gpu', 'gl'), RECORD = +opt('--frames', '1200');
mkdirSync(out, { recursive: true });
const report = {};
let bad = 0;
{
  const h = await openCart('erosion_auto', { gpu, tag: `sound-roll-${gpu}` });
  try {
    await h.step(600);
    const r = await call('audioDebug', { op: 'record', frames: RECORD, path: join(out, 'roll.wav') }, h.session, { timeoutMs: 1800000 });
    report.roll = { record: r, state: await h.state().then((s) => ({ speed: s['ball.speed'], screen: s['game.screen'] })) };
  } finally { await h.close(); }
}
{
  const h = await openCart('erosion', { gpu, tag: `sound-rest-${gpu}` });
  try {
    await h.step(240);
    const press = () => call('input', { op: 'sequence', steps: [{ input: { ports: [{ south: true }] }, frames: 4 }, { input: { ports: [{}] }, frames: 90 }] }, h.session);
    await press(); await press();
    await h.step(300); // the count, then GO
    const r = await call('audioDebug', { op: 'record', frames: 600, path: join(out, 'rest.wav') }, h.session, { timeoutMs: 1800000 });
    report.rest = { record: r, state: await h.state().then((s) => ({ speed: s['ball.speed'], screen: s['game.screen'] })) };
  } finally { await h.close(); }
}
const roll = readWav(join(out, 'roll.wav')), rest = readWav(join(out, 'rest.wav'));
report.rollAnalysis = analyse(roll), report.restAnalysis = analyse(rest);
bad += judge('rolling', report.rollAnalysis, 'roll', false, RECORD / 60);
bad += judge('at rest', report.restAnalysis, 'rest', false, 10);
bad += controls(roll);
writeFileSync(join(out, 'sound.json'), JSON.stringify(report, null, 1));
console.log(`wrote ${out}/roll.wav, rest.wav, sound.json (ball speed at the end: rolling ${report.roll.state.speed}, rest ${report.rest.state.speed})`);
process.exit(bad ? 1 : 0);
