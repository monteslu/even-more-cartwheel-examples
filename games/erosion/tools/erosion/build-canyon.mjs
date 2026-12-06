// The erosion cart's canyon asset, made from mrdoob's Erosion (Codevember 2026 / 19, MIT; vendor/LICENSE) at build
// time: his canyon (vendor/canyon.js, canyon-geometry.js, breaks.js, noise.js: his files, run as they are), worn by
// his floods (erosion-cpu.js), lit by his bounce light (bake-cpu.js) under his sky (sky-cpu.js), every vertex's
// light read and turned as his materials read it, his walk (vendor/viewer.js) sampled, and his rock's tables
// (vendor/strata.js, noise-volume.js, the sets of laminae). Written to games/erosion/assets/canyon.bin.
//   node games/erosion/tools/erosion/build-canyon.mjs [raw.bin] [--threads N] [--quick]
// (EROSION_CHECK_ONLY=1: a course's early checks only, build-course.mjs --dry)
// It writes the canyon in floats to tools/erosion/out/canyon-raw.bin (not in the repository), then packs it into the
// cart's asset (pack-canyon.mjs: quantized and meshopt-coded).
// (--quick: an eighth of the light's refining passes, for trying things.)
import { writeFileSync, mkdirSync } from 'node:fs';
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { LENGTH, BEAMS, SETS, LAMINA, seamUnder, slot, floorHeight, centre, depth, sunDirection, apart, wrap, walkingCentre } from './vendor/canyon.js';
import { packCanyon } from './pack-canyon.mjs';
import * as CANYON from './vendor/canyon.js';
import { buildCanyon, buildStones, buildBakeProxy, wornSlot } from './vendor/canyon-geometry.js';
import { strata, ribs, PERIOD } from './vendor/strata.js';
import { VOLUME } from './vendor/noise-volume.js';
import { randomSeed } from './vendor/noise.js';
import { erodeCanyon } from './erosion-cpu.js';
import { createSky } from './sky-cpu.js';
import { bake, readVertex } from './bake-cpu.js';

const HERE = dirname(fileURLToPath(import.meta.url));
const args = process.argv.slice(2);
const out = resolve(args.find(a => a.endsWith('.bin')) ?? resolve(HERE, 'out/canyon-raw.bin'));
const threadsArg = args.indexOf('--threads');
const log = (...a) => console.log(...a);
// materials.js ROCK (the walls' mean and the sand, for the bake)
const ROCK = { mean: [.54, .38, .262], sand: [.48, .355, .255] };
const t0 = performance.now();
const secs = () => ((performance.now() - t0) / 1000).toFixed(1) + ' s';

// (a course checked before the long work: nothing that takes a ball in or knocks it within a few metres past a
// checkpoint, where a fall puts it back)
if (CANYON.COURSE) {
  const COURSE = CANYON.COURSE, bad = [];
  const checkpoints = [1, 2, 3, 4].map(k => LENGTH * k / 5);
  for (const f of COURSE.features) {
    const dm = f.t0 !== undefined ? COURSE.dOf(f.t0) : COURSE.dOf(f.t), d1 = f.t1 !== undefined ? COURSE.dOf(f.t1) : dm;
    if (['pit', 'trench', 'quick', 'rock'].includes(f.kind) && checkpoints.some(c => (c > dm - (f.r ?? 0) - 1 && c < d1 + 1) || (dm - (f.r ?? 0) > c && dm - (f.r ?? 0) - c < 4.5)))
      bad.push(`${f.kind} at d ${dm.toFixed(1)}: too near a checkpoint (${checkpoints.map(c => c.toFixed(1)).join(', ')})`);
  }
  // (and the floor level and clear within 5 m of where each beam lands: a slope there turns its pool of sun to the
  // camera, and the metering darkens the slot round it)
  // (and the floor not raised where the crack opens overhead: the sand came up into the sun there, pools of it blown
  // out to white)
  for (let d = 0; d < LENGTH; d += .5) if (COURSE.base(d) > .3 && CANYON.opening(COURSE.tOf(d)) > .3) { bad.push(`the floor is raised under an opening at d ${d.toFixed(1)}`); break; }
  for (const beam of BEAMS) {
    const db = COURSE.dOf(beam.floorT);
    for (let a = -4.5; a <= 4.5; a += .25) if (Math.abs(COURSE.base(db + a)) > .05) { bad.push(`the floor rises or dips within 5 m of the beam at d ${db.toFixed(1)}`); break; }
    for (const f of COURSE.features) {
      if (f.kind === 'bank') continue;
      const lo = COURSE.dOf(f.t0 ?? f.t) - (f.r ?? 0) - (f.kind === 'kicker' ? f.len : 0), hi = COURSE.dOf(f.t1 ?? f.t) + (f.r ?? 0) + (f.kind === 'kicker' ? f.fall + (f.drop ? 4 : 0) : 0);
      if (apart((lo + hi) / 2, db) < (hi - lo) / 2 + 4.5) bad.push(`${f.kind} at d ${COURSE.dOf(f.t).toFixed(1)}: within 5 m of the beam at d ${db.toFixed(1)}`);
    }
  }
  if (bad.length) throw new Error('build-canyon: the course is refused:\n  ' + bad.join('\n  '));
  if (process.env.EROSION_CHECK_ONLY) { log('course: its early checks pass'); process.exit(0); }
}
const eroded = erodeCanyon({ onProgress: p => p > .99 && log(`erosion: done ${secs()}`) });
log(`erosion: ${eroded.steps} floods over ${eroded.cells} cells, mean ${eroded.mean.toFixed(4)} m, most ${eroded.most.toFixed(3)} m (${secs()})`);
const canyon = buildCanyon({ eroded });
const stones = buildStones({ eroded });
const proxy = buildBakeProxy({ eroded });
log(`canyon: ${canyon.walls.length} wall pieces, ${canyon.walls.reduce((s, g) => s + g.index.count / 3, 0)} wall triangles, sand ${canyon.floor.index.count / 3}, stones ${stones.length} pieces (${secs()})`);
const sky = createSky();
log(`sky: sun ${sky.illuminance.toFixed(0)} lux, colour ${sky.color.map(v => v.toFixed(3))}, sky scale ${sky.scale.toFixed(1)}, tint ${sky.tint.map(v => v.toFixed(3))}`);
const lit = await bake({ proxy, edges: canyon.edges, sky, rock: ROCK.mean, sand: ROCK.sand, threads: threadsArg >= 0 ? +args[threadsArg + 1] : undefined, log });
log(`bake: ${lit.rays} rays a point in ${lit.seconds.toFixed(0)} s`);

// ── the writer ──
const chunks = [];
let size = 0;
const put = typed => { const b = Buffer.from(typed.buffer, typed.byteOffset, typed.byteLength); chunks.push(b); size += b.length; };
const u32 = (...v) => put(Uint32Array.from(v));
const f32 = a => put(a instanceof Float32Array ? a : Float32Array.from(a));

// meshes: kind 0 wall, 1 sand, 2 stones, 3 the ball's mirror walls (the bake's coarse walls), 4 its mirror sand
const meshes = [];
for (const g of canyon.walls) meshes.push([0, g]);
meshes.push([1, canyon.floor]);
for (const g of stones) meshes.push([2, g]);
for (const g of proxy.walls) meshes.push([3, g]);
u32(0x3142524d, meshes.length); // 'MRB1'
const v7 = new Float32Array(7);
for (const [kind, g] of meshes) {
  const p = g.attributes.position.array, n = g.attributes.normal.array, b = g.attributes.bake.array, nv = p.length / 3, idx = g.index.array;
  const light = new Float32Array(nv * 3), lobe = new Float32Array(nv * 4), tone = kind === 2 ? g.attributes.tone.array : null;
  for (let v = 0; v < nv; v++) {
    readVertex(lit, [b[v * 3], b[v * 3 + 1], b[v * 3 + 2]], v7);
    light.set(v7.subarray(0, 3), v * 3);
    // (a stone's light is not turned: the level its light is read at, and its tone)
    if (tone) lobe.set([0, 0, v7[0] * .2126 + v7[1] * .7152 + v7[2] * .0722 + 1e-3, tone[v]], v * 4); else lobe.set(v7.subarray(3, 7), v * 4);
  }
  // (a light that is not a number: the bake read where it has no points; refused, with where)
  for (const [name, arr, w] of [['light', light, 3], ['lobe', lobe, 4]]) {
    let bad = 0, first = -1;
    for (let k = 0; k < arr.length; k++) if (!Number.isFinite(arr[k])) { bad++; if (first < 0) first = Math.floor(k / w); }
    if (bad) {
      const v = first;
      throw new Error(`build-canyon: mesh kind ${kind}: ${bad} ${name} values are not numbers (first at vertex ${v}, bake place ${[b[v * 3], b[v * 3 + 1], b[v * 3 + 2]].map(x => x.toFixed(3))}, position ${[p[v * 3], p[v * 3 + 1], p[v * 3 + 2]].map(x => x.toFixed(2))})`);
    }
  }
  const span = g.userData.span ?? [0, LENGTH];
  u32(kind, nv, idx.length); f32([span[0], span[1]]);
  f32(new Float32Array(p)); f32(new Float32Array(n)); f32(light); f32(lobe); put(Uint32Array.from(idx));
}
log(`meshes: ${meshes.length}, ${(size / 1048576).toFixed(1)} MB (${secs()})`);

// the centreline (canyon.js's table, for centre() and locate() in the cart)
{
  const N = 4096, c = {}, tab = new Float32Array(N * 2);
  // (sampled at the table's own points: centre() between them is its mix)
  for (let i = 0; i < N; i++) { centre(i / N * LENGTH, c); tab[i * 2] = c.x; tab[i * 2 + 1] = c.z; }
  u32(N); f32([LENGTH]); f32(tab);
}

// the walk (viewer.js): the camera and the ball every 1/30 s round its loop
const { walkView, TOUR_PERIOD, PATH, locate } = await import('./vendor/viewer.js');
const room = wornSlot(eroded);
let walkStartT = 0;
const roomRows = [];
const BALL = { radius: .43, sunk: .02 };
const STANDS = [.15, .3, .43, .6, .8], HALVES = STANDS.map(h => Math.sqrt(Math.max(0, BALL.radius ** 2 - (h - BALL.radius + BALL.sunk) ** 2)) + .02);
function settle(p, guess) {
  const at = locate(p, guess, {}), c = at.c, sand = {}, gap = {};
  slot(at.t, 0, sand);
  const ground = floorHeight(at.t, at.u, sand);
  let low = -Infinity, high = Infinity;
  for (let k = 0; k < STANDS.length; k++) { room(at.t, ground + STANDS[k], gap); low = Math.max(low, gap.centre - gap.left + HALVES[k]); high = Math.min(high, gap.centre + gap.right - HALVES[k]); }
  const u = low < high ? Math.min(high, Math.max(low, at.u)) : (low + high) / 2;
  p.x += c.nx * (u - at.u); p.z += c.nz * (u - at.u);
  p.y = floorHeight(at.t, u, sand) + BALL.radius - BALL.sunk;
  return at.t;
}
{
  const DT = 1 / 30, n = Math.ceil(TOUR_PERIOD / DT), rows = new Float32Array(n * 12), view = { position: { x: 0, y: 0, z: 0, set(x, y, z) { this.x = x; this.y = y; this.z = z; return this; }, lerpVectors(a, b, f) { this.x = a.x + (b.x - a.x) * f; this.y = a.y + (b.y - a.y) * f; this.z = a.z + (b.z - a.z) * f; return this; } } };
  const { Vector3 } = await import('three');
  view.position = new Vector3();
  let guess = 0;
  for (let k = 0; k < n; k++) {
    walkView(k * DT, view);
    const ball = PATH.point(view.s, new Vector3());
    guess = settle(ball, PATH.t(view.s));
    rows.set([view.position.x, view.position.y, view.position.z, view.yaw, view.pitch, ball.x, ball.y, ball.z, view.s, view.t, 0, 0], k * 12);
    if (k === 0) walkStartT = view.t;
  }
  u32(n); f32([TOUR_PERIOD, DT, PATH.total]); f32(rows);
  log(`walk: ${TOUR_PERIOD.toFixed(1)} s round, ${n} samples`);
}

// the ball's room (for rolling it): every 5 cm round the loop, the sand's height every 10 cm across from -4 to 4 m off
// the centreline, and the least and most u its middle may have; on a course (canyon.js COURSE, course-ground.mjs) also
// the least and most it may have in the air (the slot from 60 cm over the sand to 2 m, the ball's whole width
// clear of it), and where the walk's line crosses (the safe line round what the course has in the way: the bot's)
const COURSE = CANYON.COURSE;
{
  const step = .05, n = Math.round(LENGTH / step), across = 81, extra = COURSE ? 5 : 2, tab = new Float32Array(n * (across + extra)), sand = {}, gap = {};
  const safe = new Float64Array(n).fill(NaN);
  if (COURSE) for (let s = 0; s < PATH.total; s += .02) {
    const p = PATH.point(s, { set(x, y, z) { this.x = x; this.y = y; this.z = z; return this; } }), at = locate(p, PATH.t(s), {}), i = Math.round(at.t / step) % n;
    safe[i] = at.u;
  }
  if (COURSE) for (let i = 0; i < n; i++) if (Number.isNaN(safe[i])) { let a = i, b = i; while (Number.isNaN(safe[(a + n) % n])) a--; while (Number.isNaN(safe[b % n])) b++; safe[i] = safe[(a + n) % n] + (safe[b % n] - safe[(a + n) % n]) * (i - a) / (b - a); }
  for (let i = 0; i < n; i++) {
    const t = i * step;
    slot(t, 0, sand);
    for (let k = 0; k < across; k++) tab[i * (across + extra) + k] = floorHeight(t, -4 + k * .1, sand);
    // (on a course, the sand under the safe line: the middle may be a sinkhole)
    const ground = floorHeight(t, COURSE ? safe[i] : sand.centre + (sand.right - sand.left) / 2, sand);
    let low = -Infinity, high = Infinity;
    for (let k = 0; k < STANDS.length; k++) { room(t, ground + STANDS[k], gap); low = Math.max(low, gap.centre - gap.left + HALVES[k]); high = Math.min(high, gap.centre + gap.right - HALVES[k]); }
    tab[i * (across + extra) + across] = low; tab[i * (across + extra) + across + 1] = high;
    roomRows.push([low, high]);
    if (COURSE) {
      let lo = -Infinity, hi = Infinity;
      for (let y = .6; y <= 2.01; y += .2) { room(t, ground + y, gap); lo = Math.max(lo, gap.centre - gap.left + BALL.radius + .03); hi = Math.min(hi, gap.centre + gap.right - BALL.radius - .03); }
      tab.set([lo, hi, safe[i]], i * (across + extra) + across + 2);
    }
  }
  // (a course's table flagged in its count across: the cart reads the three more numbers a row)
  u32(n, across | (COURSE ? 0x10000 : 0)); f32([step]); f32(tab);
}

// the light: sun direction, illuminance, colour; the sky's scale and tint
f32([sky.toSun[0], sky.toSun[1], sky.toSun[2], sky.illuminance, sky.color[0], sky.color[1], sky.color[2], sky.scale, sky.tint[0], sky.tint[1], sky.tint[2], 0]);

// the rock's columns (strata.js): level 0, r slope, g tone (or groove), b pale line, a height (mm)
function level0(c, g, b) {
  const T = c.height.length, step = PERIOD / T * 1000, out = new Float32Array(T * 4), h = c.height;
  for (let i = 0; i < T; i++) out.set([(h[(i + 1) % T] - h[(i + T - 1) % T]) / (2 * step), g[i], b[i], h[i]], i * 4);
  return out;
}
const column = strata(), ribbed = ribs();
u32(column.height.length); f32([PERIOD]);
f32(level0(column, column.tone, column.line));
f32(level0(ribbed, ribbed.groove, new Float64Array(ribbed.height.length)));

// the noise volume (noise-volume.js, seed 11), as an atlas of its 64 slices, 8 by 8, each with a texel of border
{
  const { TEXELS, field } = VOLUME, random = randomSeed(11), values = new Float32Array(TEXELS ** 3 * 4);
  for (let channel = 0; channel < 4; channel++) field(random, values, channel);
  const TILE = TEXELS + 2, W = TILE * 8, atlas = new Float32Array(W * W * 4);
  for (let z = 0; z < TEXELS; z++) {
    const ox = (z % 8) * TILE, oy = Math.floor(z / 8) * TILE;
    for (let y = -1; y <= TEXELS; y++) for (let x = -1; x <= TEXELS; x++) {
      const sx = (x + TEXELS) % TEXELS, sy = (y + TEXELS) % TEXELS, s = ((z * TEXELS + sy) * TEXELS + sx) * 4, d = ((oy + y + 1) * W + ox + x + 1) * 4;
      for (let k = 0; k < 4; k++) atlas[d + k] = values[s + k];
    }
  }
  u32(W, TEXELS); f32(atlas);
}

// the sets of laminae (canyon.js SETS), as materials.js's uniform arrays: bases, dips, kinds
{
  const n = SETS.list.length, tab = new Float32Array(n * 12);
  SETS.list.forEach(({ offset, wave, dip, shift, red, tone }, k) => {
    tab.set([offset * LAMINA.bedHeight, ...wave, dip[0], dip[1], shift, 0, red, tone, seamUnder(k + SETS.from) ? 1 : 0, 0], k * 12);
  });
  u32(n, SETS.from); f32(tab);
}

// the beams (canyon.js BEAMS), for the streams and the sound
{
  u32(BEAMS.length);
  f32(BEAMS.flatMap(b => [b.t, b.floorT, b.topT, b.along, b.depth, b.x, b.z, b.drift]));
}

// the sand streams (streams.js sources(): through the beams, and in the shade along the slot), each where it leaves
// the rock: x, z, top, bottom, seed, flow
{
  const rnd = s => () => { s = (s * 16807) % 2147483647; return s / 2147483647; };
  const column = (t, u) => {
    const s = {}, bottom = floorHeight(t, u), top = depth(t) - .15;
    let y = bottom + .3;
    for (; y < top; y += .2) { room(t, y, s); if (u < s.centre - s.left + .03 || u > s.centre + s.right - .03) break; }
    return { bottom, top: Math.min(y, top) };
  };
  const list = [], next = rnd(7), c = {}, k = 1 / sunDirection.y;
  for (const beam of BEAMS) {
    centre(beam.floorT, c);
    beam.lines.forEach(({ dt, size }, i) => {
      if (i > 0 && next() < .5) return;
      const h = 3 + 4 * next(), x0 = beam.x + c.tx * dt, z0 = beam.z + c.tz * dt;
      const x = x0 + sunDirection.x * h * k + (next() - .5) * .3 * size, z = z0 + sunDirection.z * h * k + (next() - .5) * .3 * size;
      const at = locate({ x, z }, beam.floorT), { bottom, top } = column(at.t, at.u);
      if (top - bottom > 4) list.push([x, z, top, bottom, next() * 100, .8 + .4 * next()]);
    });
  }
  for (let i = 0; i < 10; i++) {
    const t = wrap((i + next()) * LENGTH / 10);
    if (BEAMS.some(beam => apart(beam.floorT, t) < 6)) continue;
    const s = room(t, 1, {}), walk = walkingCentre(t);
    let best = null;
    for (const side of [-1, 1]) for (const f of [.15, .3]) {
      const u = side < 0 ? s.centre - s.left + f : s.centre + s.right - f;
      if (Math.abs(u - walk) < .6) continue;
      const col = column(t, u);
      if (col.top - col.bottom > 8 && (!best || col.top > best.top)) best = { u, ...col };
    }
    if (!best) continue;
    centre(t, c);
    list.push([c.x + c.nx * best.u, c.z + c.nz * best.u, best.top, best.bottom, next() * 100, .5 + .4 * next()]);
  }
  u32(list.length);
  f32(list.flat());
  log(`streams: ${list.length}`);
}

// the course's ground (course-ground.mjs), for what the sand alone cannot tell the cart: 'CRS1', the start line's t, the
// count, then a row of 8 a feature (kind, t, u, and five of the kind's own). Checked first: every floor above the walls'
// feet (Y0, canyon-geometry.js), the start line where the cart's walk puts it, every sinkhole and trench with a way past
// it wide enough for the ball between it and a wall
if (COURSE) {
  const start = walkStartT, bad = [];
  if (apart(start, COURSE.origin) > 1) bad.push(`the start line is at ${start.toFixed(2)}, the course's at ${COURSE.origin.toFixed(2)}`);
  const sand = {};
  let lowest = Infinity, at = 0;
  for (let t = 0; t < LENGTH; t += .1) { slot(t, 0, sand); for (let u = sand.centre - sand.left; u < sand.centre + sand.right; u += .1) { const h = floorHeight(t, u, sand); if (h < lowest) lowest = h, at = t; } }
  if (lowest < -1.38) bad.push(`the floor goes down to ${lowest.toFixed(2)} m at d ${COURSE.dOf(at).toFixed(1)} (the walls' feet are at -1.5)`);
  const rowOf = t => { const step = .05, n = Math.round(LENGTH / step); return Math.round(wrap(t) / step) % n; };
  for (const f of COURSE.features) {
    const dm = COURSE.dOf(f.t);
    let line = `${f.kind.padEnd(7)} d ${dm.toFixed(1).padStart(5)} u ${f.u.toFixed(2)} floor ${floorHeight(f.t, f.u).toFixed(2)}`;
    if (f.kind === 'pit' || f.kind === 'quick') {
      // (the ball's middle between the rim and the wall on the side with more room)
      let least = Infinity;
      for (let a = -f.r; a <= f.r; a += .1) {
        const t = wrap(f.t + a), half = Math.sqrt(Math.max(0, f.r * f.r - a * a)), lowU = f.u - half, highU = f.u + half;
        const r = roomRows[rowOf(t)];
        least = Math.min(least, Math.max(lowU - r[0], r[1] - highU));
      }
      line += ` way past ${least.toFixed(2)} m`;
      if (least < (f.kind === 'pit' ? 1.0 : .6)) bad.push(`${f.kind} at d ${dm.toFixed(1)}: only ${least.toFixed(2)} m for the ball beside it`);
    }
    if (f.kind === 'trench') {
      let least = Infinity;
      for (let d = COURSE.dOf(f.t0); d <= COURSE.dOf(f.t1); d += .1) {
        const t = COURSE.tOf(d), r = roomRows[rowOf(t)], s = {};
        slot(t, COURSE.lift(t) + .3, s);
        const mid = s.centre + (s.right - s.left) / 2, hw = (s.left + s.right) / 2, edge = mid + f.side * (hw - f.ledge);
        least = Math.min(least, f.side > 0 ? r[1] - edge : edge - r[0]);
      }
      line += ` ledge ${least.toFixed(2)} m for the ball's middle`;
      if (least < 1.1) bad.push(`trench at d ${dm.toFixed(1)}: its ledge leaves the ball's middle ${least.toFixed(2)} m`);
    }
    log('course: ' + line);
  }
  log(`course: the floor's lowest ${lowest.toFixed(2)} m, start ${start.toFixed(2)}`);
  if (bad.length) throw new Error('build-canyon: the course is refused:\n  ' + bad.join('\n  '));
  u32(0x31535243); f32([start]); u32(COURSE.features.length); f32(COURSE.table);
}

mkdirSync(dirname(out), { recursive: true });
const raw = Buffer.concat(chunks);
writeFileSync(out, raw);
log(`wrote ${out}: ${(size / 1048576).toFixed(1)} MB (${secs()})`);
const packed = resolve(HERE, '../../assets/canyon.bin');
writeFileSync(packed, packCanyon(raw));
log(`packed ${packed}`);
