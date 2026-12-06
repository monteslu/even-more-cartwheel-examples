// erosion: every course has what makes it fun, measured in the game's own sim through romdev (ranges only: each case
// one debug command and one input policy over its frames), on GL and WebGPU. Each check has a control that must fail.
//
//   elevation   the floor along the safe line (the asset's own table, as the cart rolls on it) rises and falls: at
//               least 1.5 m between its lowest and highest and two climbs of 80 cm or more. CONTROL: his canyon
//               (canyon.bin, the port's: a level floor) judged the same way must fail.
//   jumps       each kicker, the ball launched at it at a run's speed with the stick held forward: in the air at
//               least 0.3 s (the sim's own air time) and landed; a kicker over a trench's gap clears it. CONTROL: the
//               same at a crawl, no stick: no jump.
//   pitfalls    each sinkhole and trench: the auto cart's bot, on the safe line from 12 m before it, passes it without a
//               fall; CONTROL: a ball driven straight at it (the stick steering at it, as course.ahead shows it; for a
//               trench, into its gap at a crawl) falls in, and the fall takes it back to the last checkpoint
//               (game.falls counts it, the ball back at the checkpoint before the hole)
//   hazards     each rockfall: the ball held still where the stones fall: a shadow on the sand for at least 1.5 s
//               before the stone lands (the warning), then the stone strikes it (hazard.hits). CONTROL: the warning
//               cut to nothing (rockwarn 0) must fail the warning's length. Each quicksand: the ball rolled into it
//               at 4 m/s, stick held, is held under 1.8 m/s; CONTROL: the same on plain sand is not.
//   speed-ups   each chute: the auto cart's bot launched into it at 4 m/s: over 7 m/s (the stick alone tops out at
//               5.2); CONTROL: the stick held forward on the level start straight stays under it.
//   marks       the course's marks on the sand (quicksand, chutes, a stone's shadow) lie on the ground: at most 3 cm
//               off it anywhere; CONTROL: laid 8 cm higher ("marks 0.08") must be caught.
//   node tests/erosion-fun.mjs [--gpu gl|webgpu|gl,webgpu] [--course 0,1,2] [--out out/erosion/fun]
import { readFileSync, mkdirSync, writeFileSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { openCart, call, gpusArg } from './lib/romdev.mjs';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const args = process.argv.slice(2);
const opt = (k, d) => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : d; };
const COURSES = [['Ember Slot', 'course-303.bin'], ['Copper Narrows', 'course-808.bin'], ['Saltlight Gorge', 'course-777.bin']];
const which = opt('--course', '0,1,2').split(',').map(Number);
const OUT = resolve(opt('--out', join(ROOT, 'out/erosion/fun')));
mkdirSync(OUT, { recursive: true });
const KIND = { 1: 'sinkhole', 2: 'trench', 3: 'kicker', 4: 'quicksand', 5: 'chute', 6: 'bank', 7: 'rockfall' };
let fail = 0;
const report = [];
function verdict(ok, line, control = false) {
  // (a control passes when its check fails)
  const good = control ? !ok : ok;
  console.log(`${good ? 'ok  ' : 'FAIL'} ${control ? 'CONTROL ' : ''}${line}${control ? (ok ? ' (NOT caught)' : ' (caught)') : ''}`);
  report.push({ ok: good, control, line });
  if (!good) fail = 1;
}

// ── elevation, from the asset (its room table: the floor every 10 cm across, every 5 cm round; the safe line) ──
function floorAlongSafe(file) {
  const b = readFileSync(file), dv = new DataView(b.buffer, b.byteOffset, b.byteLength);
  let at = 0;
  const u32 = () => { const v = dv.getUint32(at, true); at += 4; return v; }, f32 = () => { const v = dv.getFloat32(at, true); at += 4; return v; };
  if (u32() !== 0x3242524d) throw new Error(`${file}: not a packed canyon`);
  const count = u32();
  for (let m = 0; m < count; m++) {
    at += 4 * 3 + 4 * 2 + 4 * 6;
    const vlen = u32(), ilen = u32();
    u32();
    at += vlen + ((4 - (vlen % 4)) % 4) + ilen + ((4 - (ilen % 4)) % 4);
  }
  const cn = u32(); f32(); at += cn * 8;
  const wn = u32(); f32(); f32(); f32(); at += wn * 48;
  const rn = u32(), acrossRaw = u32(), step = f32(), across = acrossRaw & 0xffff, course = !!(acrossRaw & 0x10000), stride = across + (course ? 5 : 2);
  const heights = [];
  for (let i = 0; i < rn; i++) {
    const row = at + i * stride * 4, h = (k) => dv.getFloat32(row + k * 4, true);
    const low = h(across), high = h(across + 1), safe = course ? h(across + 4) : (low + high) / 2;
    const k = Math.min(across - 1.001, Math.max(0, (safe + 4) / 0.1)), j = Math.floor(k), w = k - j;
    heights.push(h(j) + (h(j + 1) - h(j)) * w);
  }
  return { step, heights };
}
function judgeElevation({ step, heights }) {
  // (eased over a metre: the sand's ripples are not climbs)
  const n = heights.length, k = Math.round(0.5 / step), sm = heights.map((_, i) => { let s = 0; for (let j = -k; j <= k; j++) s += heights[(i + j + n) % n]; return s / (2 * k + 1); });
  const lo = Math.min(...sm), hi = Math.max(...sm);
  // climbs: from a low to the next high, at least 0.8 m (hysteresis 0.3 m)
  let climbs = 0, low = sm[0], high = sm[0], rising = false;
  for (const h of sm) {
    if (!rising) { low = Math.min(low, h); if (h > low + 0.3) rising = true, high = h; }
    else { high = Math.max(high, h); if (h < high - 0.3) { if (high - low >= 0.8) climbs++; rising = false, low = h; } }
  }
  if (rising && high - low >= 0.8) climbs++;
  return { range: hi - lo, climbs, ok: hi - lo >= 1.5 && climbs >= 2 };
}
for (const c of which) {
  const e = judgeElevation(floorAlongSafe(join(ROOT, 'games/erosion/assets', COURSES[c][1])));
  verdict(e.ok, `${COURSES[c][0]}: elevation along the safe line ${e.range.toFixed(2)} m from lowest to highest, ${e.climbs} climbs of 80 cm or more`);
}
{
  const e = judgeElevation(floorAlongSafe(join(ROOT, 'games/erosion/assets/canyon.bin')));
  verdict(e.ok, `his canyon (level floor): elevation ${e.range.toFixed(2)} m, ${e.climbs} climbs`, true);
}

// ── in the game ──
// a policy that holds the stick (ly) for `frames` frames, recording the fields every frame
const FIELDS = ['ball.vel', 'course.ahead', 'ball.u', 'ball.air', 'ball.air_last', 'ball.lands', 'ball.speed', 'game.falls', 'hazard.rock', 'hazard.shadow', 'hazard.hits', 'ball.d', 'ball.quick', 'ball.chute', 'ball.pos', 'game.screen'];
// (aim: the stick steers at the nearest hole, gap or patch ahead, as a player driving straight at it would)
const policy = (frames, ly, stopAt = -1, aim = false) => `(() => {
  const R = [];
  return (f, h, t) => {
    R.push([f['ball.air'], f['ball.air_last'], f['ball.lands'], f['ball.speed'], f['game.falls'], f['hazard.rock'], f['hazard.shadow'], f['hazard.hits'], f['ball.d'], f['ball.quick'], f['ball.chute'], (f['ball.pos'] || [0, 0, 0])[1], f['ball.u'], Math.hypot((f['ball.vel'] || [0, 0, 0])[0], (f['ball.vel'] || [0, 0, 0])[2])]);
    const d = f['ball.d'];
    if (t.frame + 1 >= ${frames} || (${stopAt} >= 0 && d > ${stopAt} && d < ${stopAt} + 20)) return { stop: true, result: R };
    const a = f['course.ahead'] || [-1, 0, 0];
    const lx = ${aim} && a[0] >= 0 && a[0] < 12 ? Math.max(-1, Math.min(1, a[1] * 1.5)) : 0;
    return { ports: [{ axes: { ly: ${ly}, lx } }] };
  };
})()`;
const col = { air: 0, airLast: 1, lands: 2, speed: 3, falls: 4, rock: 5, shadow: 6, hits: 7, d: 8, quick: 9, chute: 10, y: 11, u: 12, vel: 13 };
const cases = {};
async function run(h, command, frames, ly, stopAt = -1, aim = false) {
  await h.command(command);
  const r = await call('input', { op: 'policy', script: policy(frames, ly, stopAt, aim), every: 1, delay: 1, maxFrames: frames + 5, fields: FIELDS }, h.session, { timeoutMs: 1200000 });
  if (!r || !Array.isArray(r.result)) throw new Error(`${command}: the policy returned no record: ${JSON.stringify(r).slice(0, 300)}`);
  cases[`${h.session} ${command}`] = r.result;
  return r.result;
}
const press = (h, button, after) => call('input', { op: 'sequence', steps: [{ input: { ports: [{ [button]: true }] }, frames: 4 }, { input: { ports: [{}] }, frames: after }] }, h.session);
async function toCourse(h, c) {
  await h.step(240);
  await press(h, 'south', 60);
  for (let i = 0; i < c; i++) await press(h, 'right', 20);
  await press(h, 'south', 30);
  // (the course built and its reflections baked under the loading page, then the count)
  for (let n = 0; n < 12; n++) { await h.step(120); const st = await h.state(); if (st['game.screen'] >= 3) break; }
  await h.step(200);
}

for (const gpu of gpusArg(process.argv)) {
  for (const c of which) {
    const name = `${COURSES[c][0]} ${gpu}`;
    const h = await openCart('erosion', { gpu, seed: null, tag: `fun-${gpu}-${c}` });
    let feats = [];
    try {
      await toCourse(h, c);
      const fr = await h.command('features');
      feats = fr.features.map(([kind, d, u, a0, a1, a2, a3, a4, safe]) => ({ kind, d, u, a: [a0, a1, a2, a3, a4], safe }));
      const counts = {};
      for (const f of feats) counts[KIND[f.kind]] = (counts[KIND[f.kind]] || 0) + 1;
      console.log(`${name}: ${JSON.stringify(counts)}`);
      for (const need of ['kicker', 'rockfall', 'quicksand', 'chute']) verdict(!!counts[need], `${name}: has ${need}`);
      verdict(!!(counts.sinkhole || counts.trench), `${name}: has a sinkhole or a trench`);
      // marks
      const m = await h.command('marks');
      verdict(m.worst <= 0.03, `${name}: the marks on the sand at most ${(m.worst * 100).toFixed(1)} cm off the ground`);
      const mc = await h.command('marks 0.08');
      verdict(mc.worst <= 0.03, `${name}: the marks laid 8 cm higher: ${(mc.worst * 100).toFixed(1)} cm off the ground`, true);
      await h.command('marks 0');
      // jumps
      for (const f of feats.filter((x) => x.kind === 3)) {
        const across = f.a[4] ? '' : '';
        // (a kicker over a trench's gap: launched on its side, the gap's)
        const trench = feats.find((x) => x.kind === 2 && x.d > f.d && x.d - f.d < 2);
        // (its gap's middle: the safe line is on the ledge, half the floor's width from it)
        const u = trench ? trench.u - trench.a[1] * trench.a[2] / 2 : '';
        const R = await run(h, `launch ${(f.d - (trench ? 3 : 6)).toFixed(2)} 5.2 ${u === '' ? '' : u.toFixed(2)}${across}`, 200, -1);
        const air = Math.max(...R.map((r) => r[col.airLast])), landed = R.at(-1)[col.lands] > R[0][col.lands];
        verdict(air >= 0.3 && landed, `${name}: kicker at ${f.d.toFixed(1)} m: in the air ${air.toFixed(2)} s, landed${trench ? ' (over the trench)' : ''}; falls ${R.at(-1)[col.falls] - R[0][col.falls]}`);
        if (trench) verdict(R.at(-1)[col.falls] === R[0][col.falls], `${name}: the jump at ${f.d.toFixed(1)} m clears the trench`);
        const C = await run(h, `launch ${(f.d - 2.6).toFixed(2)} 1 ${u === '' ? '' : u.toFixed(2)}`, 150, 0);
        const cair = Math.max(...C.map((r) => r[col.airLast]));
        verdict(cair >= 0.3, `${name}: kicker at ${f.d.toFixed(1)} m at a crawl: in the air ${cair.toFixed(2)} s`, true);
      }
      // pitfalls: the controls here (driven straight at them); the safe line below on the auto cart
      for (const f of feats.filter((x) => x.kind === 1 || x.kind === 2)) {
        let R;
        if (f.kind === 1) R = await run(h, `launch ${(f.d - 7).toFixed(2)} 4 ${f.u.toFixed(2)}`, 300, -1, -1, true);
        else R = await run(h, `launch ${(f.d - 0.1).toFixed(2)} 1.5 ${(f.safe - f.a[1] * Math.max(1.3, f.a[2] + 0.2)).toFixed(2)}`, 300, -0.4, -1, true);
        const falls = R.at(-1)[col.falls] - R[0][col.falls], at = R.findIndex((r) => r[col.falls] > R[0][col.falls]), back = at >= 0 ? R[Math.min(R.length - 1, at + 50)][col.d] : -1;
        verdict(falls === 0, `${name}: ${KIND[f.kind]} at ${f.d.toFixed(1)} m driven straight at: ${falls} fall(s), taken back to ${back.toFixed(1)} m`, true);
        if (falls) verdict(back < f.d - 2 && back >= Math.floor(f.d / 30) * 30 - 1, `${name}: the fall at ${f.d.toFixed(1)} m takes the ball back to the last checkpoint (${back.toFixed(1)} m)`);
      }
      // rockfall
      for (const f of feats.filter((x) => x.kind === 7)) {
        for (const warn of [null, 0]) {
          if (warn !== null) await h.command(`rockwarn ${warn}`);
          const R = await run(h, `launch ${f.d.toFixed(2)} 0 ${f.u.toFixed(2)}`, 420, 0);
          if (warn !== null) await h.command('rockwarn 1.1');
          // (the warning of the stone that struck: the frames of shadow and fall up to the strike, unbroken)
          const hit = R.findIndex((r) => r[col.hits] > R[0][col.hits]);
          let first = hit;
          while (first > 0 && R[first - 1][col.rock] > 0) first--;
          const telegraph = first >= 0 && hit > first ? (hit - first) / 60 : 0, shade = Math.max(...R.map((r) => r[col.shadow]));
          if (warn === null) {
            verdict(telegraph >= 1.5 && hit > 0 && shade >= 0.4, `${name}: rockfall at ${f.d.toFixed(1)} m: its shadow ${telegraph.toFixed(2)} s before it struck (darkest ${shade.toFixed(2)}), struck ${hit > 0 ? 'yes' : 'no'}`);
          } else verdict(telegraph >= 1.5, `${name}: rockfall at ${f.d.toFixed(1)} m with the warning cut: ${telegraph.toFixed(2)} s`, true);
        }
      }
      // quicksand
      for (const f of feats.filter((x) => x.kind === 4)) {
        const R = await run(h, `launch ${(f.d - 2.5).toFixed(2)} 4 ${f.u.toFixed(2)}`, 150, -1);
        const deep = R.findIndex((r) => r[col.quick] > 0.6), inside = R.filter((r) => r[col.quick] > 0.3), slow = inside.length ? Math.min(...inside.map((r) => r[col.speed])) : 99;
        verdict(deep >= 0 && slow < 1.8, `${name}: quicksand at ${f.d.toFixed(1)} m holds the ball to ${slow.toFixed(2)} m/s with the stick held`);
        const C = await run(h, `launch 1 4`, 150, -1);
        const cslow = Math.min(...C.slice(60).map((r) => r[col.speed]));
        verdict(cslow < 1.8, `${name}: plain sand with the stick held: at least ${cslow.toFixed(2)} m/s`, true);
      }
      // (the chutes: with the auto cart's bot below, which steers down them as a player does)
      const C = await run(h, `launch 0.5 4`, 200, -1);
      const ctop = Math.max(...C.map((r) => r[col.vel]));
      verdict(ctop >= 7, `${name}: the same push on the level start: up to ${ctop.toFixed(2)} m/s`, true);
      await h.shot(join(OUT, `${gpu}-${c}-end.png`));
      const st = await h.state();
      verdict(!st['cw.gpu.errors'] && !(st['cw.three.missing_states'] && String(st['cw.three.missing_states']).trim()), `${name}: no GPU errors, no missing programs (${st['cw.three.missing_states'] || 'none'})`);
    } catch (e) { console.log(`FAIL ${name}: ${e.stack || e.message}`); fail = 1; } finally { await h.close(); }
    // the safe line: the auto cart's bot from 12 m before each pitfall, on past it; and down each chute
    const pits = feats.filter((x) => x.kind === 1 || x.kind === 2);
    const b = await openCart('erosion_auto', { gpu, seed: null, tag: `fun-safe-${gpu}-${c}` });
    try {
      await b.step(300);
      if (c) { await b.command(`course ${COURSES[c][1]}`); for (let n = 0; n < 12; n++) { await b.step(120); const st = await b.state(); if (st['game.screen'] >= 3 && st['view.triangles'] > 0) break; } await b.step(120); }
      for (const f of pits) {
        const R = await run(b, `launch ${(f.d - 12).toFixed(2)} 3`, 900, 0, +(f.d + (f.kind === 2 ? f.a[0] : 0) + 4).toFixed(2));
        const falls = R.at(-1)[col.falls] - R[0][col.falls], d = R.at(-1)[col.d];
        verdict(falls === 0 && d > f.d, `${name}: the bot on the safe line past the ${KIND[f.kind]} at ${f.d.toFixed(1)} m: ${falls} fall(s), on to ${d.toFixed(1)} m`);
      }
      for (const f of feats.filter((x) => x.kind === 5)) {
        const R = await run(b, `launch ${(f.d + 0.5).toFixed(2)} 4`, 200, 0, +(f.d + f.a[0]).toFixed(2));
        const top = Math.max(...R.map((r) => r[col.vel])), on = Math.max(...R.map((r) => r[col.chute]));
        verdict(top >= 7 && on > 0.5, `${name}: chute at ${f.d.toFixed(1)} m (${f.a[0].toFixed(1)} m long), the bot down it: up to ${top.toFixed(2)} m/s`);
      }
    } catch (e) { console.log(`FAIL ${name} (safe line): ${e.stack || e.message}`); fail = 1; } finally { await b.close(); }
  }
}
writeFileSync(join(OUT, 'report.json'), JSON.stringify(report, null, 1));
writeFileSync(join(OUT, 'cases.json'), JSON.stringify(cases));
console.log(fail ? 'erosion-fun: FAILED' : 'erosion-fun: all ok');
process.exit(fail);
