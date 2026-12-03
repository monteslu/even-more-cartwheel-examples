// The bounce light of mrdoob's Erosion (Codevember 2026 / 19, MIT; vendor/LICENSE), bake.js, on the CPU: the same
// radiosity at the coarse canyon's points (the sun's direct light with one shadow ray; passes of cosine-distributed
// rays on the R2 sequence, each landing on the light leaving the surface it meets or seeing the sky; the sunlit
// sand's spots added directly; after each pass the speckles taken out, the edge-avoiding a-trous smoothing and the
// exitance set for the next; the light's directions smoothed likewise; the points by the aretes worked out apart),
// with his constants and his schedule of passes, weights and spreads. His ran in WebGPU compute shaders through
// three-mesh-bvh's GPU BVH over the first half minute of the walk; this runs once, when the cart's canyon asset is
// built, in worker threads through three-mesh-bvh's CPU BVH, to the same end state (every pass of every stage).
import { Worker, isMainThread, parentPort, workerData } from 'node:worker_threads';
import { availableParallelism } from 'node:os';
import { fileURLToPath } from 'node:url';

const RAYS = 8, BOUNCES = 6, SAMPLES = 12, REFINE = 130, FEW = 2, EVERY = 16, BIAS = .01, SPOT_RANGE = 12;
const UNLIKE = [1.25, 1.7];
const R2 = [3242174889, 2447445414];
const KERNEL = [1 / 16, 1 / 4, 3 / 8, 1 / 4, 1 / 16];
const REC = [.2126, .7152, .0722];
const lum = (a, i) => a[i] * REC[0] + a[i + 1] * REC[1] + a[i + 2] * REC[2];
const smoothstep = (a, b, x) => { const t = Math.min(1, Math.max(0, (x - a) / (b - a))); return t * t * (3 - 2 * t); };
const fract = x => x - Math.floor(x);
// three's TSL hash (PCG), of a uint, to [0, 1)
const hash = seed => {
  const state = (Math.imul(seed >>> 0, 747796405) + 2891336453) >>> 0;
  const word = Math.imul(((state >>> ((state >>> 28) + 4)) ^ state) >>> 0, 277803737) >>> 0;
  return (((word >>> 22) ^ word) >>> 0) / 4294967296;
};

// ── the main thread: lays out the points, hands the passes to the workers in his order ──
export async function bake({ proxy, edges, sky, rock, sand, threads = Math.max(1, availableParallelism() - 2), log = () => {} }) {
  const { walls, floor, columns: COLS, rows: { wall: WALL_ROWS, floor: FLOOR_ROWS } } = proxy;
  const WALL = COLS * WALL_ROWS, POINTS = 2 * WALL + COLS * FLOOR_ROWS, COUNT = POINTS + 4;
  const sab = n => new Float32Array(new SharedArrayBuffer(n * 4));
  const positions = sab(COUNT * 4), normals = sab(COUNT * 4), mesh = sab(COUNT * 3);
  const indexCount = [...walls, floor].reduce((sum, g) => sum + g.index.count, 6);
  const index = new Uint32Array(new SharedArrayBuffer(indexCount * 4));
  let offset = 0, indexed = 0;
  [...walls, floor].forEach((geometry, part) => {
    const p = geometry.attributes.position.array, own = proxy.points.position[part], n = proxy.points.normal[part], bowl = proxy.points.bowl[part], count = p.length / 3;
    mesh.set(p, offset * 3);
    for (let i = 0; i < count; i++) {
      for (let a = 0; a < 3; a++) { positions[(offset + i) * 4 + a] = own[i * 3 + a]; normals[(offset + i) * 4 + a] = n[i * 3 + a]; }
      normals[(offset + i) * 4 + 3] = bowl[i];
    }
    for (const v of geometry.index.array) index[indexed++] = v + offset;
    offset += count;
  });
  if (offset !== POINTS) throw new Error(`bake grid of ${POINTS} points, meshes of ${offset}`);
  [[-200, -200], [200, -200], [-200, 200], [200, 200]].forEach(([x, z], i) => mesh.set([x, -1.6, z], (POINTS + i) * 3));
  index.set([POINTS, POINTS + 2, POINTS + 1, POINTS + 1, POINTS + 2, POINTS + 3], indexed);
  const names = ['sun', 'spots', 'gathered', 'direction', 'directionSmooth', 'directionScratch', 'directionSpare', 'light', 'scratch', 'spare', 'exitance'];
  const buffers = Object.fromEntries(names.map(n => [n, sab(COUNT * 4)]));
  const EDGES = edges.sharp.length / 4, edgeLight = sab(Math.max(1, EDGES) * 12), edgeAt = sab(Math.max(1, EDGES) * 4), edgeSharp = sab(Math.max(1, EDGES) * 4);
  edgeAt.set(edges.at); edgeSharp.set(edges.sharp);
  const shared = { positions, normals, mesh, index, buffers, edgeLight, edgeAt, edgeSharp, COLS, WALL_ROWS, FLOOR_ROWS, WALL, POINTS, COUNT, EDGES, rock, sand,
    sunLight: sky.color.map(c => c * sky.illuminance), toSun: sky.toSun, skyScale: sky.scale * Math.PI, tint: sky.tint };
  const workers = Array.from({ length: threads }, () => new Worker(fileURLToPath(import.meta.url), { workerData: shared }));
  const pending = new Map();
  let id = 0;
  for (const w of workers) w.on('message', m => { const done = pending.get(m.id); pending.delete(m.id); m.error ? done.reject(new Error(m.error)) : done.resolve(m); });
  const call = (w, msg) => new Promise((resolve, reject) => { const k = id++; pending.set(k, { resolve, reject }); w.postMessage({ ...msg, id: k }); });
  // a job over [0, count) split among the workers
  const all = (op, count, extra = {}) => Promise.all(workers.map((w, k) => call(w, { op, from: Math.floor(count * k / threads), to: Math.floor(count * (k + 1) / threads), ...extra })));
  const t0 = performance.now();
  await Promise.all(workers.map(w => call(w, { op: 'init' })));
  log(`bake: ${POINTS} points, ${threads} threads, BVH ${((performance.now() - t0) / 1000).toFixed(1)} s`);
  await all('sun', POINTS);
  // the sunlit sand's spots
  const sun = buffers.sun, list = [];
  const at = (c, r, a) => floor.attributes.position.array[(c * FLOOR_ROWS + r) * 3 + a];
  const distance = (c0, r0, c1, r1) => Math.hypot(at(c1, r1, 0) - at(c0, r0, 0), at(c1, r1, 1) - at(c0, r0, 1), at(c1, r1, 2) - at(c0, r0, 2));
  for (let c = 0; c < COLS - 1; c++) for (let r = 0; r < FLOOR_ROWS; r++) {
    const i = 2 * WALL + c * FLOOR_ROWS + r;
    if (sun[i * 4] + sun[i * 4 + 1] + sun[i * 4 + 2] <= 0) continue;
    const along = distance(c ? c - 1 : COLS - 2, r, c + 1, r) / 2;
    const across = distance(c, Math.max(0, r - 1), c, Math.min(FLOOR_ROWS - 1, r + 1)) / (r > 0 && r < FLOOR_ROWS - 1 ? 2 : 1);
    const n = [normals[i * 4], normals[i * 4 + 1], normals[i * 4 + 2]];
    list.push(...[0, 1, 2].map(a => positions[i * 4 + a] + n[a] * BIAS), along * across, ...n, 0, ...[0, 1, 2].map(a => sun[i * 4 + a] * sand[a]), 0);
  }
  log(`bake: ${list.length / 12} sunlit points of sand`);
  if (list.length) await all('spots', POINTS, { spots: list });
  const smoothing = async (cast, spread) => {
    await all('despeckle', POINTS, { input: 'gathered', output: 'spare', cast });
    await all('smooth', POINTS, { input: 'spare', output: 'scratch', step: 1, sigma: .35, spread });
    await all('smooth', POINTS, { input: 'scratch', output: 'spare', step: 2, sigma: .6, spread });
    await all('smooth', POINTS, { input: 'spare', output: 'scratch', step: 4, sigma: 1, spread });
    await all('smooth', POINTS, { input: 'scratch', output: 'light', step: 8, sigma: 1.6, spread, end: true });
    await all('smoothDir', POINTS, { input: 'direction', output: 'directionScratch', step: 1, sigma: .35, spread });
    await all('smoothDir', POINTS, { input: 'directionScratch', output: 'directionSpare', step: 2, sigma: .6, spread });
    await all('smoothDir', POINTS, { input: 'directionSpare', output: 'directionScratch', step: 4, sigma: 1, spread });
    await all('smoothDir', POINTS, { input: 'directionScratch', output: 'directionSmooth', step: 8, sigma: 1.6, spread });
    if (EDGES) await all('edges', EDGES);
  };
  const passes = BOUNCES + SAMPLES + REFINE * RAYS / FEW;
  for (let k = 0; k < passes; k++) {
    const early = k < BOUNCES + SAMPLES, rays = early ? RAYS : FEW, before = early ? k * RAYS : (BOUNCES + SAMPLES) * RAYS + (k - BOUNCES - SAMPLES) * FEW;
    const weight = k < BOUNCES ? 1 : rays / (before - BOUNCES * RAYS + rays);
    await all('trace', POINTS, { rays, firstRay: before, weight });
    const cast = before + rays, spread = Math.max(.62, Math.min(1, 1.5 / Math.sqrt(Math.max(1, (before + rays) / RAYS - BOUNCES) / 3)));
    if (early || (k - BOUNCES - SAMPLES) % EVERY === EVERY - 1 || k === passes - 1) await smoothing(cast, spread);
    if (process.env.BAKE_DEBUG) { // (development: each pass's light, and stop after pass N)
      const st = n => { const a = buffers[n]; let m = 0, mx = 0, bad = 0; for (let i = 0; i < POINTS; i++) { const l = a[i * 4] * .2126 + a[i * 4 + 1] * .7152 + a[i * 4 + 2] * .0722; if (!(l >= -1e30 && l <= 1e30)) bad++; else { m += l; mx = Math.max(mx, l); } } return n + ' ' + (m / POINTS).toFixed(1) + '/' + mx.toFixed(0) + (bad ? ' bad ' + bad : ''); }; log('pass ' + k + ': ' + ['sun', 'spots', 'gathered', 'light', 'exitance'].map(st).join(', ')); if (k >= +process.env.BAKE_DEBUG) process.exit(0); }
    if (k % 20 === 19 || k === passes - 1) log(`bake: pass ${k + 1}/${passes}, ${cast} rays a point, ${((performance.now() - t0) / 1000).toFixed(0)} s`);
  }
  for (const w of workers) await w.terminate();
  return { POINTS, WALL, WALL_ROWS, FLOOR_ROWS, COLS, light: buffers.light, normals, direction: buffers.directionSmooth, edgeLight, rays: (BOUNCES + SAMPLES) * RAYS + REFINE * RAYS, seconds: (performance.now() - t0) / 1000 };
}

// What a fine vertex reads (bake.js between() and turned()): its bake place (the attribute), the light gathered
// there, and the lobe its light is turned by for the normal of each pixel ({v * level, level}); `strength` is
// look.turn (1).
export function readVertex(b, place, out, strength = 1) {
  const { light, normals, direction, edgeLight, WALL, WALL_ROWS, FLOOR_ROWS } = b;
  const g = [0, 0, 0], n = [0, 0, 0], d = [0, 0, 0, 0];
  if (place[0] < 0) {
    const e = (Math.floor(-place[0] - .5)) * 12;
    for (let a = 0; a < 3; a++) { g[a] = edgeLight[e + a]; n[a] = edgeLight[e + 4 + a]; }
    for (let a = 0; a < 4; a++) d[a] = edgeLight[e + 8 + a];
  } else {
    const i = Math.floor(place[0]) >>> 4, rows = i < 2 * WALL ? WALL_ROWS : FLOOR_ROWS, fy = place[1], fz = place[2];
    const four = (src, k) => { const A = src[i * 4 + k], B = src[(i + rows) * 4 + k], C = src[(i + 1) * 4 + k], D = src[(i + rows + 1) * 4 + k]; const l = A + (B - A) * fy, r = C + (D - C) * fy; return l + (r - l) * fz; };
    for (let a = 0; a < 3; a++) { g[a] = four(light, a); n[a] = four(normals, a); }
    for (let a = 0; a < 4; a++) d[a] = four(direction, a);
  }
  const nl = Math.max(Math.hypot(n[0], n[1], n[2]), 1e-4), n0 = n.map(v => v / nl);
  const M = Math.max(d[3], 1e-6), along = d[0] * n0[0] + d[1] * n0[1] + d[2] * n0[2], up = Math.min(1.5, Math.max(-1.5, (along / M - 2 / 3) * 18));
  const l1 = [0, 1, 2].map(a => (d[a] - n0[a] * along) * 4 / M + n0[a] * up), l0 = Math.max(1 - up * 2 / 3, .08);
  const G = g[0] * REC[0] + g[1] * REC[1] + g[2] * REC[2];
  const trust = smoothstep(.15, .5, M * Math.PI / Math.max(G, 1e-6));
  const full = l1.map(v => v / (l0 * 3)), fl = Math.hypot(...full), k = Math.min(fl, .85) / Math.max(fl, 1e-4) * trust * strength;
  const v = full.map(x => x * k);
  const level = (G + 1e-3) / Math.max(reading(v, n0), .05);
  out[0] = g[0]; out[1] = g[1]; out[2] = g[2];
  out[3] = v[0] * level; out[4] = v[1] * level; out[5] = v[2] * level; out[6] = level;
  return out;
}
function reading(v, n) {
  const reach = Math.max(Math.hypot(v[0], v[1], v[2]), 1e-4), q = Math.max((v[0] * n[0] + v[1] * n[1] + v[2] * n[2]) / reach * .5 + .5, 1e-4), p = reach * 2 + 1, a = (1 - reach) / (reach + 1);
  return a + (1 - a) * (p + 1) * Math.pow(q, p);
}

// ── a worker: the kernels ──
if (!isMainThread) {
  const S = workerData, { positions, normals, mesh, index, buffers, COLS, WALL_ROWS, FLOOR_ROWS, WALL, POINTS, rock, sand } = S;
  let bvh = null, Ray = null, Vector3 = null, DoubleSide = null, sky = null;
  const ray = () => new Ray();
  let R, O, D;
  // the light leaving the surface a ray lands on (w 1), nothing (w 0), or the back of a surface (w 2)
  function lookup(ox, oy, oz, dx, dy, dz, out) {
    R.origin.set(ox, oy, oz); R.direction.set(dx, dy, dz);
    const hit = bvh.raycastFirst(R, DoubleSide, 0, Infinity);
    if (!hit) { out[3] = 0; return out; }
    // (the BVH reorders its own copy of the index: the hit face's corners are its own)
    const a = hit.face.a, b = hit.face.b, c = hit.face.c;
    const ax = mesh[a * 3], ay = mesh[a * 3 + 1], az = mesh[a * 3 + 2];
    const e1x = mesh[b * 3] - ax, e1y = mesh[b * 3 + 1] - ay, e1z = mesh[b * 3 + 2] - az, e2x = mesh[c * 3] - ax, e2y = mesh[c * 3 + 1] - ay, e2z = mesh[c * 3 + 2] - az;
    const nx = e1y * e2z - e1z * e2y, ny = e1z * e2x - e1x * e2z, nz = e1x * e2y - e1y * e2x;
    if (nx * dx + ny * dy + nz * dz > 0) { out[3] = 2; return out; }
    // barycentric of the hit point
    const px = hit.point.x - ax, py = hit.point.y - ay, pz = hit.point.z - az;
    const d00 = e1x * e1x + e1y * e1y + e1z * e1z, d01 = e1x * e2x + e1y * e2y + e1z * e2z, d11 = e2x * e2x + e2y * e2y + e2z * e2z;
    const d20 = px * e1x + py * e1y + pz * e1z, d21 = px * e2x + py * e2y + pz * e2z, den = d00 * d11 - d01 * d01 || 1e-30;
    const v = (d11 * d20 - d01 * d21) / den, w = (d00 * d21 - d01 * d20) / den, u = 1 - v - w;
    const ex = buffers.exitance;
    for (let k = 0; k < 3; k++) out[k] = ex[a * 4 + k] * u + ex[b * 4 + k] * v + ex[c * 4 + k] * w;
    out[3] = 1;
    return out;
  }
  function visible(ox, oy, oz, dx, dy, dz, reach) {
    R.origin.set(ox, oy, oz); R.direction.set(dx, dy, dz);
    return bvh.raycastFirst(R, DoubleSide, 0, reach > 0 ? reach : Infinity) ? 0 : 1;
  }
  const grid = i => {
    const onWall = i < 2 * WALL, base = i < WALL ? 0 : onWall ? WALL : 2 * WALL, rows = onWall ? WALL_ROWS : FLOOR_ROWS, local = i - base;
    const column = Math.floor(local / rows) % (COLS - 1), row = local % rows;
    return { onWall, base, rows, column, row, at: base + column * rows + row };
  };
  const tap = (g, x, y) => { const r = g.row + y; return [g.base + ((g.column + COLS - 1 + x) % (COLS - 1)) * g.rows + Math.min(g.rows - 1, Math.max(0, r)), r >= 0 && r < g.rows]; };
  const shared3 = (a, b, unlike) => Math.floor(a) === Math.floor(b) ? 1 : Math.min(fract(a), fract(b)) * (1 / .9) * (1 - smoothstep(UNLIKE[0], UNLIKE[1] * UNLIKE[1], unlike));
  const ratio = (u, i, v, j) => { const a = lum(u, i * 4) + 1e-3, b = lum(v, j * 4) + 1e-3; return Math.max(a / b, b / a); };
  const alike = (j, i0, unlike) => Math.pow(Math.max(normals[j * 4] * normals[i0 * 4] + normals[j * 4 + 1] * normals[i0 * 4 + 1] + normals[j * 4 + 2] * normals[i0 * 4 + 2], 0), 8) * shared3(normals[j * 4 + 3], normals[i0 * 4 + 3], unlike);
  const ops = {
    async init() {
      const THREE = await import('three');
      const { MeshBVH } = await import('three-mesh-bvh');
      ({ Ray, Vector3, DoubleSide } = THREE);
      const geometry = new THREE.BufferGeometry();
      geometry.setAttribute('position', new THREE.BufferAttribute(new Float32Array(mesh), 3));
      geometry.setIndex(new THREE.BufferAttribute(new Uint32Array(index), 1));
      bvh = new MeshBVH(geometry, { targetLeafSize: 8 });
      R = ray();
      const { createSky } = await import('./sky-cpu.js');
      sky = createSky();
    },
    sun({ from, to }) {
      const out = buffers.sun, L = S.sunLight, s = S.toSun;
      for (let i = from; i < to; i++) {
        const nx = normals[i * 4], ny = normals[i * 4 + 1], nz = normals[i * 4 + 2], cosine = nx * s[0] + ny * s[1] + nz * s[2];
        let lit = 0;
        if (cosine > 0) lit = visible(positions[i * 4] + nx * BIAS, positions[i * 4 + 1] + ny * BIAS, positions[i * 4 + 2] + nz * BIAS, s[0], s[1], s[2], 0);
        const f = Math.max(cosine, 0) * lit;
        out[i * 4] = L[0] * f; out[i * 4 + 1] = L[1] * f; out[i * 4 + 2] = L[2] * f; out[i * 4 + 3] = 0;
      }
    },
    spots({ from, to, spots }) {
      const out = buffers.spots, count = spots.length / 12;
      for (let i = from; i < to; i++) {
        const nx = normals[i * 4], ny = normals[i * 4 + 1], nz = normals[i * 4 + 2], ox = positions[i * 4] + nx * BIAS, oy = positions[i * 4 + 1] + ny * BIAS, oz = positions[i * 4 + 2] + nz * BIAS;
        let sr = 0, sg = 0, sb = 0;
        for (let j = 0; j < count; j++) {
          const o = j * 12, dx = spots[o] - ox, dy = spots[o + 1] - oy, dz = spots[o + 2] - oz, d2 = dx * dx + dy * dy + dz * dz, reach = Math.sqrt(d2);
          const ux = dx / reach, uy = dy / reach, uz = dz / reach, lit = nx * ux + ny * uy + nz * uz, seen = -(spots[o + 4] * ux + spots[o + 5] * uy + spots[o + 6] * uz);
          if (lit > 0 && seen > 0 && d2 < SPOT_RANGE * SPOT_RANGE) {
            const share = spots[o + 3] * lit * seen / (d2 * Math.PI + spots[o + 3]) * visible(ox, oy, oz, ux, uy, uz, reach - .02);
            sr += spots[o + 8] * share; sg += spots[o + 9] * share; sb += spots[o + 10] * share;
          }
        }
        out[i * 4] = sr; out[i * 4 + 1] = sg; out[i * 4 + 2] = sb; out[i * 4 + 3] = 0;
      }
    },
    trace({ from, to, rays, firstRay, weight }) {
      const gathered = buffers.gathered, direction = buffers.direction, hit = [0, 0, 0, 0], scale = S.skyScale;
      for (let i = from; i < to; i++) {
        const nx = normals[i * 4], ny = normals[i * 4 + 1], nz = normals[i * 4 + 2];
        const ox = positions[i * 4] + nx * BIAS, oy = positions[i * 4 + 1] + ny * BIAS, oz = positions[i * 4 + 2] + nz * BIAS;
        // Duff et al.'s basis
        const sign = nz >= 0 ? 1 : -1, a = -1 / (sign + nz), b = nx * ny * a;
        const tx = nx * nx * a * sign + 1, ty = b * sign, tz = -nx * sign, bx = b, by = ny * ny * a + sign, bz = -ny;
        const offX = hash(i), offY = hash(i + POINTS);
        let sr = 0, sg = 0, sb = 0, back = 0, wx = 0, wy = 0, wz = 0;
        for (let r = 0; r < rays; r++) {
          const k = (firstRay + r) >>> 0;
          const ux = fract(offX + Math.fround((Math.imul(k, R2[0]) >>> 0)) * 2 ** -32), uy = fract(offY + Math.fround((Math.imul(k, R2[1]) >>> 0)) * 2 ** -32);
          const radius = Math.sqrt(ux), phi = uy * 2 * Math.PI, c = radius * Math.cos(phi), s = radius * Math.sin(phi), h = Math.sqrt(Math.max(0, 1 - ux));
          const dx = tx * c + bx * s + nx * h, dy = ty * c + by * s + ny * h, dz = tz * c + bz * s + nz * h;
          lookup(ox, oy, oz, dx, dy, dz, hit);
          let er = 0, eg = 0, eb = 0;
          if (hit[3] === 0) { const L = sky.radiance(dx, dy, dz); er = L[0] * scale; eg = L[1] * scale; eb = L[2] * scale; }
          else if (hit[3] === 1) { er = hit[0]; eg = hit[1]; eb = hit[2]; }
          else back++;
          sr += er; sg += eg; sb += eb;
          const l = er * REC[0] + eg * REC[1] + eb * REC[2];
          wx += dx * l; wy += dy * l; wz += dz * l;
        }
        const o = i * 4;
        gathered[o] += (sr / rays - gathered[o]) * weight; gathered[o + 1] += (sg / rays - gathered[o + 1]) * weight; gathered[o + 2] += (sb / rays - gathered[o + 2]) * weight; gathered[o + 3] += back;
        const L = (sr * REC[0] + sg * REC[1] + sb * REC[2]) / rays;
        direction[o] += (wx / rays - direction[o]) * weight; direction[o + 1] += (wy / rays - direction[o + 1]) * weight; direction[o + 2] += (wz / rays - direction[o + 2]) * weight; direction[o + 3] += (L - direction[o + 3]) * weight;
      }
    },
    despeckle({ from, to, input, output, cast }) {
      const src = buffers[input], dst = buffers[output], valid = j => src[j * 4 + 3] < cast * .25;
      for (let i = from; i < to; i++) {
        const g = grid(i), at = g.at;
        let brightest = 0, second = 0, third = 0, rr = 0, rg = 0, rb = 0;
        for (let y = -1; y <= 1; y++) for (let x = -1; x <= 1; x++) {
          if (!x && !y) continue;
          const [j, inside] = tap(g, x, y), ok = inside && valid(j), v = ok ? lum(src, j * 4) : 0, f = (ok ? 1 : 0) / (v + 1e-3);
          rr += src[j * 4] * f; rg += src[j * 4 + 1] * f; rb += src[j * 4 + 2] * f;
          third = Math.max(third, Math.min(v, second)); second = Math.max(second, Math.min(v, brightest)); brightest = Math.max(brightest, v);
        }
        const own = lum(src, at * 4), keep = third > 0 ? Math.min(third * 2 / Math.max(own, 1e-6), 1) : 1;
        const rl = Math.max(rr * REC[0] + rg * REC[1] + rb * REC[2], 1e-6), tint = [rr / rl * own, rg / rl * own, rb / rl * own];
        const o = i * 4;
        if (valid(at)) { for (let k = 0; k < 3; k++) dst[o + k] = (tint[k] + (src[at * 4 + k] - tint[k]) * keep) * keep; dst[o + 3] = 1; }
        else dst[o] = dst[o + 1] = dst[o + 2] = dst[o + 3] = 0;
      }
    },
    smooth({ from, to, input, output, step, sigma, spread, end }) {
      const src = buffers[input], dst = buffers[output], valid = j => src[j * 4 + 3] > .5;
      for (let i = from; i < to; i++) {
        const g = grid(i), at = g.at, albedo = i < 2 * WALL ? rock : sand, reach = g.onWall ? spread * spread : 1;
        const own = valid(at);
        let sr = 0, sg = 0, sb = 0, total = 0;
        for (let y = -2; y <= 2; y++) for (let x = -2; x <= 2; x++) {
          const [j, inside] = tap(g, x * step, y * step);
          if (!(inside && valid(j))) continue;
          const dx = positions[j * 4] - positions[at * 4], dy = positions[j * 4 + 1] - positions[at * 4 + 1], dz = positions[j * 4 + 2] - positions[at * 4 + 2];
          const w = KERNEL[x + 2] * KERNEL[y + 2] * alike(j, at, ratio(src, j, src, at)) * (own ? Math.exp((dx * dx + dy * dy + dz * dz) / (reach * -sigma * sigma)) : 1);
          sr += src[j * 4] * w; sg += src[j * 4 + 1] * w; sb += src[j * 4 + 2] * w; total += w;
        }
        if (total <= 1e-12) for (let y = -2; y <= 2; y++) for (let x = -2; x <= 2; x++) {
          const [j, inside] = tap(g, x * step, y * step);
          if (!(inside && valid(j))) continue;
          const w = Math.pow(Math.max(normals[j * 4] * normals[at * 4] + normals[j * 4 + 1] * normals[at * 4 + 1] + normals[j * 4 + 2] * normals[at * 4 + 2], 0), 4) * KERNEL[x + 2] * KERNEL[y + 2];
          sr += src[j * 4] * w; sg += src[j * 4 + 1] * w; sb += src[j * 4 + 2] * w; total += w;
        }
        const o = i * 4, ok = total > 1e-12, t = Math.max(total, 1e-12);
        let r0 = ok ? sr / t : 0, r1 = ok ? sg / t : 0, r2 = ok ? sb / t : 0;
        const r3 = ok ? 1 : 0;
        if (end) {
          const spots = buffers.spots, sun = buffers.sun;
          r0 += spots[o]; r1 += spots[o + 1]; r2 += spots[o + 2];
          const dr = g.onWall ? sun[o] : 0, dg = g.onWall ? sun[o + 1] : 0, db = g.onWall ? sun[o + 2] : 0, ex = buffers.exitance;
          ex[o] = albedo[0] * (r0 + dr); ex[o + 1] = albedo[1] * (r1 + dg); ex[o + 2] = albedo[2] * (r2 + db); ex[o + 3] = 0;
        }
        dst[o] = r0; dst[o + 1] = r1; dst[o + 2] = r2; dst[o + 3] = r3;
      }
    },
    smoothDir({ from, to, input, output, step, sigma, spread }) {
      const src = buffers[input], dst = buffers[output], light = buffers.light;
      for (let i = from; i < to; i++) {
        const g = grid(i), at = g.at, reach = g.onWall ? spread * spread : 1;
        const s = [0, 0, 0, 0];
        let total = 0;
        for (let y = -2; y <= 2; y++) for (let x = -2; x <= 2; x++) {
          const [j, inside] = tap(g, x * step, y * step);
          if (!(inside && light[j * 4 + 3] > .5)) continue;
          const dx = positions[j * 4] - positions[at * 4], dy = positions[j * 4 + 1] - positions[at * 4 + 1], dz = positions[j * 4 + 2] - positions[at * 4 + 2];
          const w = KERNEL[x + 2] * KERNEL[y + 2] * alike(j, at, ratio(light, j, light, at)) * Math.exp((dx * dx + dy * dy + dz * dz) / (reach * -sigma * sigma));
          const bright = src[j * 4 + 3] / Math.max(lum(light, j * 4), 1e-6), sound = 1 - smoothstep(2, 4, bright);
          for (let k = 0; k < 4; k++) s[k] += src[j * 4 + k] * w * sound;
          total += w * sound;
        }
        const o = i * 4;
        if (total > 1e-12) for (let k = 0; k < 4; k++) dst[o + k] = s[k] / total;
        else for (let k = 0; k < 4; k++) dst[o + k] = src[at * 4 + k];
      }
    },
    edges({ from, to }) {
      const light = buffers.light, dir = buffers.directionSmooth, out = S.edgeLight, rows = WALL_ROWS;
      for (let index = from; index < to; index++) {
        const hx = S.edgeAt[index * 4], hy = S.edgeAt[index * 4 + 1], hz = S.edgeAt[index * 4 + 2], packed = S.edgeAt[index * 4 + 3] >>> 0;
        const i = packed >>> 4, mask = packed & 15;
        const first = mask & 1 ? i : mask & 2 ? i + rows : mask & 4 ? i + 1 : i + rows + 1;
        const bowl = normals[first * 4 + 3], ap = [S.edgeSharp[index * 4], S.edgeSharp[index * 4 + 1], S.edgeSharp[index * 4 + 2], S.edgeSharp[index * 4 + 3]];
        const base = i < WALL ? 0 : WALL, column = Math.floor((i - base) / rows), row = (i - base) % rows, sigma = Math.max(hy, 0) * .014 + .26;
        const l = [0, 0, 0], n = [0, 0, 0], tw = [0, 0, 0, 0];
        let total = 0;
        for (let x = -2; x <= 3; x++) for (let y = -2; y <= 3; y++) {
          const c = (column + x + COLS - 1) % (COLS - 1), r = row + y, k = base + c * rows + Math.min(WALL_ROWS - 1, Math.max(0, r));
          const dx = positions[k * 4] - hx, dy = positions[k * 4 + 1] - hy, dz = positions[k * 4 + 2] - hz;
          const inside = r >= 0 && r < WALL_ROWS, same = Math.floor(normals[k * 4 + 3]) === Math.floor(bowl);
          const w = Math.exp((dx * dx + dy * dy + dz * dz) / -(sigma * sigma)) * (inside && same ? 1 : 0) * (light[k * 4 + 3] * .999 + .001);
          for (let a = 0; a < 3; a++) { l[a] += light[k * 4 + a] * w; n[a] += normals[k * 4 + a] * w; }
          for (let a = 0; a < 4; a++) tw[a] += dir[k * 4 + a] * w;
          total += w;
        }
        const some = total > 1e-9, over = Math.max(total, 1e-9);
        const own = some ? l.map(v => v / over) : [light[first * 4], light[first * 4 + 1], light[first * 4 + 2]];
        const p = ap[1] >>> 0, four = (src, k) => { const A = src[p * 4 + k], B = src[(p + rows) * 4 + k], C = src[(p + 1) * 4 + k], D = src[(p + rows + 1) * 4 + k]; const lo = A + (B - A) * ap[2], hi = C + (D - C) * ap[2]; return lo + (hi - lo) * ap[3]; };
        const allL = [0, 1, 2].map(k => four(light, k)), a = own[0] * REC[0] + own[1] * REC[1] + own[2] * REC[2] + 1e-3, b = allL[0] * REC[0] + allL[1] * REC[1] + allL[2] * REC[2] + 1e-3;
        const sharp = Math.max(ap[0], smoothstep(UNLIKE[0], UNLIKE[1], Math.max(a / b, b / a)));
        const o = index * 12;
        for (let k = 0; k < 3; k++) out[o + k] = allL[k] + (own[k] - allL[k]) * sharp;
        out[o + 3] = 1;
        for (let k = 0; k < 3; k++) { const f = four(normals, k), m = some ? n[k] / over : normals[first * 4 + k]; out[o + 4 + k] = f + (m - f) * sharp; }
        out[o + 7] = 0;
        for (let k = 0; k < 4; k++) { const f = four(dir, k), m = some ? tw[k] / over : dir[first * 4 + k]; out[o + 8 + k] = f + (m - f) * sharp; }
      }
    }
  };
  parentPort.on('message', async m => {
    try { await ops[m.op](m); parentPort.postMessage({ id: m.id }); } catch (e) { parentPort.postMessage({ id: m.id, error: e.stack || String(e) }); }
  });
}
