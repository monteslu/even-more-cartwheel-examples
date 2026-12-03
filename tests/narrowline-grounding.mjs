// narrowline: nothing floats. Every stone of every shipped canyon (games/narrowline/assets/course-*.bin, as the cart
// loads them) is found in its stones mesh (the triangles that share corners) and must touch: a corner at most TOL over
// the ground straight under it (the sand, or a wall's foot), or a corner that near a wall's face, or the stone in the
// rock behind a wall's face (hidden). Anything else floats. The stones are laid on the canyon's analytic floor
// (tools/erosion/vendor/canyon-geometry.js, lay()) and seated in the sand the player sees by tools/erosion/
// seat-stones.mjs; this checks them against the meshes as the cart draws them (the canyons before seating had 60 to
// 116 floating stones each).
// CONTROL, which must fail: the same check with every stone of the first course raised until its lowest corner is 3 cm
// over the ground under it; nine in ten of those in the open at least must be caught (a raised stone by a wall leans
// on it).
//   node tests/narrowline-grounding.mjs [course.bin ...]     (needs npm install in games/narrowline/tools/erosion)
import { readFileSync, readdirSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const G = join(ROOT, 'games/narrowline');
const { MeshoptDecoder } = await import(pathToFileURL(join(G, 'tools/erosion/node_modules/meshoptimizer/index.js')).href);
await MeshoptDecoder.ready;
const TOL = 0.01; // metres: a stone's lowest corner at most a centimetre over the ground under it
const KIND_WALL = 0, KIND_SAND = 1, KIND_STONES = 2, STRIDE = 28;

/** the meshes of a packed canyon ('MRB2', tools/erosion/pack-canyon.mjs): kind, positions, indices */
function load(file) {
  const b = readFileSync(file), dv = new DataView(b.buffer, b.byteOffset, b.byteLength);
  let at = 0;
  const u32 = () => { const v = dv.getUint32(at, true); at += 4; return v; }, f32 = () => { const v = dv.getFloat32(at, true); at += 4; return v; };
  if (u32() !== 0x3242524d) throw new Error(`${file}: not an MRB2 canyon`);
  const count = u32(), meshes = [];
  for (let m = 0; m < count; m++) {
    const kind = u32(), nv = u32(), ni = u32();
    f32(), f32();
    const lo = [f32(), f32(), f32()], step = [f32(), f32(), f32()];
    const vlen = u32(), ilen = u32(), isize = u32();
    const venc = b.subarray(at, at + vlen); at += vlen + ((4 - (vlen % 4)) % 4);
    const ienc = b.subarray(at, at + ilen); at += ilen + ((4 - (ilen % 4)) % 4);
    const vb = new Uint8Array(nv * STRIDE);
    MeshoptDecoder.decodeVertexBuffer(vb, nv, STRIDE, venc);
    const ib = new Uint8Array(ni * isize);
    MeshoptDecoder.decodeIndexBuffer(ib, ni, isize, ienc);
    const u16 = new Uint16Array(vb.buffer), i16 = new Int16Array(vb.buffer), pos = new Float32Array(nv * 3), q = new Uint32Array(nv * 3), ny = new Float32Array(nv);
    for (let v = 0; v < nv; v++) for (let k = 0; k < 3; k++) { q[v * 3 + k] = u16[v * (STRIDE / 2) + k]; pos[v * 3 + k] = lo[k] + q[v * 3 + k] * step[k]; }
    // (the normal's height: octahedral, pack-canyon.mjs)
    for (let v = 0; v < nv; v++) {
      let x = i16[v * (STRIDE / 2) + 4] / 32767, y = i16[v * (STRIDE / 2) + 5] / 32767;
      const z = 1 - Math.abs(x) - Math.abs(y);
      if (z < 0) { const a = (1 - Math.abs(y)) * (x >= 0 ? 1 : -1); y = (1 - Math.abs(x)) * (y >= 0 ? 1 : -1); x = a; }
      ny[v] = y / Math.hypot(x, y, z);
    }
    const idx = isize === 2 ? Uint32Array.from(new Uint16Array(ib.buffer)) : new Uint32Array(ib.buffer);
    meshes.push({ kind, pos, q, idx, ny });
  }
  return meshes;
}

/** the ground's triangles in a grid of 0.5 m cells over x and z, for the heights straight below a point */
function groundOf(meshes) {
  const tris = [], cell = 0.5, grid = new Map();
  for (const m of meshes) {
    if (m.kind !== KIND_SAND && m.kind !== KIND_WALL) continue;
    for (let i = 0; i < m.idx.length; i += 3) {
      const t = [m.idx[i], m.idx[i + 1], m.idx[i + 2]].map((v) => [m.pos[v * 3], m.pos[v * 3 + 1], m.pos[v * 3 + 2]]);
      const n = tris.push(t) - 1;
      const x0 = Math.floor(Math.min(t[0][0], t[1][0], t[2][0]) / cell), x1 = Math.floor(Math.max(t[0][0], t[1][0], t[2][0]) / cell);
      const z0 = Math.floor(Math.min(t[0][2], t[1][2], t[2][2]) / cell), z1 = Math.floor(Math.max(t[0][2], t[1][2], t[2][2]) / cell);
      for (let x = x0; x <= x1; x++) for (let z = z0; z <= z1; z++) { const k = `${x},${z}`; if (!grid.has(k)) grid.set(k, []); grid.get(k).push(n); }
    }
  }
  /** the highest ground at or below y + 0.5 straight under (x, z), or null */
  return (x, y, z) => {
    let best = null;
    for (const n of grid.get(`${Math.floor(x / cell)},${Math.floor(z / cell)}`) || []) {
      const [a, b, c] = tris[n];
      const d = (b[2] - c[2]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[2] - c[2]);
      if (Math.abs(d) < 1e-12) continue;
      const l1 = ((b[2] - c[2]) * (x - c[0]) + (c[0] - b[0]) * (z - c[2])) / d, l2 = ((c[2] - a[2]) * (x - c[0]) + (a[0] - c[0]) * (z - c[2])) / d, l3 = 1 - l1 - l2;
      if (l1 < -1e-6 || l2 < -1e-6 || l3 < -1e-6) continue;
      const h = l1 * a[1] + l2 * b[1] + l3 * c[1];
      if (h <= y + 0.5 && (best === null || h > best)) best = h;
    }
    return best;
  };
}

/** the stones of a stones mesh: its triangles joined where they share a corner (the same quantized position) */
function stonesOf(m) {
  const nv = m.pos.length / 3, parent = Int32Array.from({ length: nv }, (_, i) => i), byPos = new Map();
  const find = (v) => { while (parent[v] !== v) v = parent[v] = parent[parent[v]]; return v; };
  const join2 = (a, b) => { a = find(a), b = find(b); if (a !== b) parent[a] = b; };
  for (let v = 0; v < nv; v++) { const k = `${m.q[v * 3]},${m.q[v * 3 + 1]},${m.q[v * 3 + 2]}`; if (byPos.has(k)) join2(v, byPos.get(k)); else byPos.set(k, v); }
  for (let i = 0; i < m.idx.length; i += 3) join2(m.idx[i], m.idx[i + 1]), join2(m.idx[i], m.idx[i + 2]);
  const groups = new Map();
  for (let v = 0; v < nv; v++) { const r = find(v); if (!groups.has(r)) groups.set(r, []); groups.get(r).push(v); }
  return [...groups.values()];
}

/** the walls' triangles near a set of points (within a metre): the distance from a point to the nearest wall face
 * (metres) */
function wallsNear(meshes, points) {
  const cell = 0.25, want = new Set(), grid = new Map(), tris = [];
  const key = (x, y, z) => `${Math.floor(x / cell)},${Math.floor(y / cell)},${Math.floor(z / cell)}`;
  for (const [x, y, z] of points) for (let a = -4; a <= 4; a++) for (let b = -4; b <= 4; b++) for (let c = -4; c <= 4; c++) want.add(key(x + a * cell, y + b * cell, z + c * cell));
  for (const m of meshes) {
    if (m.kind !== KIND_WALL) continue;
    for (let i = 0; i < m.idx.length; i += 3) {
      const t = [m.idx[i], m.idx[i + 1], m.idx[i + 2]].map((v) => [m.pos[v * 3], m.pos[v * 3 + 1], m.pos[v * 3 + 2]]);
      const lo = [0, 1, 2].map((k) => Math.floor(Math.min(t[0][k], t[1][k], t[2][k]) / cell)), hi = [0, 1, 2].map((k) => Math.floor(Math.max(t[0][k], t[1][k], t[2][k]) / cell));
      let n = -1;
      for (let x = lo[0]; x <= hi[0]; x++) for (let y = lo[1]; y <= hi[1]; y++) for (let z = lo[2]; z <= hi[2]; z++) {
        const k = `${x},${y},${z}`;
        if (!want.has(k)) continue;
        if (n < 0) n = tris.push(t) - 1;
        if (!grid.has(k)) grid.set(k, []);
        grid.get(k).push(n);
      }
    }
  }
  const near = (p) => {
    let best = Infinity;
    for (const n of grid.get(key(...p)) || []) best = Math.min(best, pointTri(p, ...tris[n]));
    return best;
  };
  return { near };
}

/** what is straight over a point: the nearest wall face above it, and which way that face looks (its normal's height,
 * the walls' normals face the open slot); a face over a point that looks up has the point behind it, in the rock */
function wallOver(meshes) {
  const tris = [], cell = 0.5, grid = new Map();
  for (const m of meshes) {
    if (m.kind !== KIND_WALL) continue;
    for (let i = 0; i < m.idx.length; i += 3) {
      const vs = [m.idx[i], m.idx[i + 1], m.idx[i + 2]], t = vs.map((v) => [m.pos[v * 3], m.pos[v * 3 + 1], m.pos[v * 3 + 2], m.ny[v]]);
      const n = tris.push(t) - 1, xs = t.map((p) => p[0]), zs = t.map((p) => p[2]);
      for (let x = Math.floor(Math.min(...xs) / cell); x <= Math.floor(Math.max(...xs) / cell); x++)
        for (let z = Math.floor(Math.min(...zs) / cell); z <= Math.floor(Math.max(...zs) / cell); z++) {
          const k = `${x},${z}`;
          if (!grid.has(k)) grid.set(k, []);
          grid.get(k).push(n);
        }
    }
  }
  return ([x, y, z]) => {
    let best = Infinity, look = 0;
    for (const n of grid.get(`${Math.floor(x / cell)},${Math.floor(z / cell)}`) || []) {
      const [a, b, c] = tris[n], d = (b[2] - c[2]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[2] - c[2]);
      if (Math.abs(d) < 1e-12) continue;
      const l1 = ((b[2] - c[2]) * (x - c[0]) + (c[0] - b[0]) * (z - c[2])) / d, l2 = ((c[2] - a[2]) * (x - c[0]) + (a[0] - c[0]) * (z - c[2])) / d, l3 = 1 - l1 - l2;
      if (l1 < -1e-6 || l2 < -1e-6 || l3 < -1e-6) continue;
      const h = l1 * a[1] + l2 * b[1] + l3 * c[1];
      if (h > y && h < best) best = h, look = l1 * a[3] + l2 * b[3] + l3 * c[3];
    }
    return best === Infinity ? null : { height: best, look };
  };
}

/** the distance from point p to triangle abc */
function pointTri(p, a, b, c) {
  const sub = (u, v) => [u[0] - v[0], u[1] - v[1], u[2] - v[2]], dot = (u, v) => u[0] * v[0] + u[1] * v[1] + u[2] * v[2];
  const ab = sub(b, a), ac = sub(c, a), ap = sub(p, a), d1 = dot(ab, ap), d2 = dot(ac, ap);
  const at = (q) => Math.hypot(p[0] - q[0], p[1] - q[1], p[2] - q[2]), mix = (s, t) => [a[0] + ab[0] * s + ac[0] * t, a[1] + ab[1] * s + ac[1] * t, a[2] + ab[2] * s + ac[2] * t];
  if (d1 <= 0 && d2 <= 0) return at(a);
  const bp = sub(p, b), d3 = dot(ab, bp), d4 = dot(ac, bp);
  if (d3 >= 0 && d4 <= d3) return at(b);
  const vc = d1 * d4 - d3 * d2;
  if (vc <= 0 && d1 >= 0 && d3 <= 0) return at(mix(d1 / (d1 - d3), 0));
  const cp = sub(p, c), d5 = dot(ab, cp), d6 = dot(ac, cp);
  if (d6 >= 0 && d5 <= d6) return at(c);
  const vb = d5 * d2 - d1 * d6;
  if (vb <= 0 && d2 >= 0 && d6 <= 0) return at(mix(0, d2 / (d2 - d6)));
  const va = d3 * d6 - d5 * d4;
  if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) { const w = (d4 - d3) / ((d4 - d3) + (d5 - d6)); return at([b[0] + (c[0] - b[0]) * w, b[1] + (c[1] - b[1]) * w, b[2] + (c[2] - b[2]) * w]); }
  const den = 1 / (va + vb + vc);
  return at(mix(vb * den, vc * den));
}

/** each stone's contact: the least height of any of its corners over the ground straight under it (the sand or a
 * wall); where no corner is in that ground, the nearest any corner comes to a wall's face (a stone in the walls'
 * foot), and whether the stone is in the rock (the wall face straight over its middle looks up: it is behind the
 * face, hidden or half buried). A stone touches when either distance is at most TOL or it is in
 * the rock. */
function check(meshes, lift = null) {
  const ground = groundOf(meshes), out = { stones: 0, floating: [], worst: -Infinity, gaps: [], byWall: 0, inRock: 0 };
  const loose = [];
  let n = -1;
  for (const m of meshes.filter((x) => x.kind === KIND_STONES)) {
    for (const s of stonesOf(m)) {
      n++;
      let dy = 0;
      if (lift) {
        let low = Infinity;
        for (const v of s) { const g = ground(m.pos[v * 3], m.pos[v * 3 + 1], m.pos[v * 3 + 2]); if (g !== null) low = Math.min(low, m.pos[v * 3 + 1] - g); }
        dy = lift.by - low;
      }
      out.stones++;
      let gap = Infinity, where = null;
      for (const v of s) {
        const x = m.pos[v * 3], y = m.pos[v * 3 + 1] + dy, z = m.pos[v * 3 + 2], g = ground(x, y, z);
        if (g !== null && y - g < gap) gap = y - g, where = [x, y, z];
      }
      if (gap <= TOL) { out.gaps.push(gap); out.worst = Math.max(out.worst, gap); continue; }
      loose.push({ m, s, dy, gap, where });
    }
  }
  // (the stones not in the ground under them: do they lean on a wall, or are they in the rock?)
  const corners = ({ m, s, dy }) => s.map((v) => [m.pos[v * 3], m.pos[v * 3 + 1] + dy, m.pos[v * 3 + 2]]);
  const wall = loose.length ? wallsNear(meshes, loose.flatMap(corners)) : null, over = loose.length ? wallOver(meshes) : null;
  for (const st of loose) {
    const { s, gap, where } = st, cs = corners(st);
    let near = Infinity;
    for (const p of cs) near = Math.min(near, wall.near(p));
    const g = Math.min(gap, near);
    if (g <= TOL) { out.gaps.push(g); out.worst = Math.max(out.worst, g); out.byWall++; continue; }
    const mid = [0, 1, 2].map((k) => cs.reduce((a, p) => a + p[k], 0) / cs.length), up = over(mid);
    if (up && up.look > 0) { out.inRock++; continue; }
    out.gaps.push(g), out.worst = Math.max(out.worst, g);
    out.floating.push({ gap: gap === Infinity ? null : +gap.toFixed(4), wall: near === Infinity ? null : +near.toFixed(4), at: (where || mid).map((n) => +n.toFixed(2)), corners: s.length });
  }
  return out;
}

const named = process.argv.slice(2).filter((a) => !a.startsWith("--"));
const files = named.length ? named.map((f) => resolve(f))
  : readdirSync(join(G, 'assets')).filter((n) => /^course-.*\.bin$/.test(n)).sort().map((n) => join(G, 'assets', n));
let fail = 0;
for (const f of files) {
  const meshes = load(f), r = check(meshes);
  const name = f.split('/').pop();
  console.log(`${r.floating.length ? 'FAIL' : 'ok  '} ${name}: ${r.stones} stones, of those in the open the farthest from touching ${(r.worst * 100).toFixed(2)} cm over the ground` +
    `${r.floating.length ? `, ${r.floating.length} floating (over ${TOL * 100} cm): ${JSON.stringify(r.floating.slice(0, 5))}` : ''}${r.byWall ? `, ${r.byWall} leaning on a wall` : ''}${r.inRock ? `, ${r.inRock} in the rock behind a wall's face` : ''}`);
  if (process.argv.includes("--detail")) console.log("  gaps up to 1, 2, 3, 5, 10, 30, 100 cm:", [0.01, 0.02, 0.03, 0.05, 0.1, 0.3, 1].map((t) => r.gaps.filter((g) => g <= t).length).join(" "), JSON.stringify(r.floating.filter((x) => x.gap > 0.05).slice(0, 6)));
  if (r.floating.length) fail = 1;
}
{
  const meshes = load(files[0]), before = check(meshes), r = check(meshes, { by: 0.03 });
  const open = before.stones - before.inRock, caught = r.floating.length >= 0.9 * open;
  console.log(`${caught ? 'ok  ' : 'FAIL'} CONTROL: ${files[0].split("/").pop()} with every stone raised to 3 cm over the ground: ${r.floating.length} of the ${open} in the open caught as floating (at least 90% must be)${caught ? "" : ": NOT caught"}`);
  if (!caught) fail = 1;
}
process.exit(fail);
