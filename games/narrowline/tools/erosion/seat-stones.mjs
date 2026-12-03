// The stones seated in the sand. Erosion's stones (vendor/canyon-geometry.js, buildStones) are laid on the canyon's
// analytic floor and sunk a little; the sand the player sees is a triangulated grid over the eroded floor, which here
// and there lies a centimetre or two under that curve, so a few small stones in every course stood clear of it. Each
// stone (its triangles that share corners) whose lowest corner over the ground (the sand, or a wall's foot) is above
// it by up to REACH is lowered until it is as far under it as the stone is sunk where it lies right (a fifth of its
// height); stones with no ground under any corner or farther over it (in the rock behind a wall's face) and stones
// already in the ground are left as they are.
//   seatStones(meshes)   meshes: [{ kind, pos: Float32Array, idx }] (pack-canyon.mjs's), the stones moved in place
//   node games/narrowline/tools/erosion/seat-stones.mjs <course.bin> ...   (a packed canyon rewritten seated)
import { readFileSync, writeFileSync } from 'node:fs';
import { resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { MeshoptDecoder, MeshoptEncoder } from 'meshoptimizer';

const KIND_WALL = 0, KIND_SAND = 1, KIND_STONES = 2, SINK = 0.2, REACH = 0.1;

/** the ground's height straight under (x, z): the highest sand or wall triangle there at or below y + 0.5, or null */
function sandOf(meshes) {
  const tris = [], cell = 0.5, grid = new Map();
  for (const m of meshes) {
    if (m.kind !== KIND_SAND && m.kind !== KIND_WALL) continue;
    for (let i = 0; i < m.idx.length; i += 3) {
      const t = [m.idx[i], m.idx[i + 1], m.idx[i + 2]].map((v) => [m.pos[v * 3], m.pos[v * 3 + 1], m.pos[v * 3 + 2]]);
      const n = tris.push(t) - 1;
      const xs = t.map((p) => p[0]), zs = t.map((p) => p[2]);
      for (let x = Math.floor(Math.min(...xs) / cell); x <= Math.floor(Math.max(...xs) / cell); x++)
        for (let z = Math.floor(Math.min(...zs) / cell); z <= Math.floor(Math.max(...zs) / cell); z++) {
          const k = `${x},${z}`;
          if (!grid.has(k)) grid.set(k, []);
          grid.get(k).push(n);
        }
    }
  }
  return (x, y, z) => {
    let best = null;
    for (const n of grid.get(`${Math.floor(x / cell)},${Math.floor(z / cell)}`) || []) {
      const [a, b, c] = tris[n], d = (b[2] - c[2]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[2] - c[2]);
      if (Math.abs(d) < 1e-12) continue;
      const l1 = ((b[2] - c[2]) * (x - c[0]) + (c[0] - b[0]) * (z - c[2])) / d, l2 = ((c[2] - a[2]) * (x - c[0]) + (a[0] - c[0]) * (z - c[2])) / d, l3 = 1 - l1 - l2;
      if (l1 < -1e-6 || l2 < -1e-6 || l3 < -1e-6) continue;
      const h = l1 * a[1] + l2 * b[1] + l3 * c[1];
      if (h <= y + 0.5 && (best === null || h > best)) best = h;
    }
    return best;
  };
}

/** a stones mesh's stones: lists of its vertices, joined by shared triangles and by corners at the same place */
function stonesOf(m) {
  const nv = m.pos.length / 3, parent = Int32Array.from({ length: nv }, (_, i) => i), at = new Map();
  const find = (v) => { while (parent[v] !== v) v = parent[v] = parent[parent[v]]; return v; };
  const join = (a, b) => { a = find(a), b = find(b); if (a !== b) parent[a] = b; };
  for (let v = 0; v < nv; v++) {
    const k = `${m.pos[v * 3].toFixed(4)},${m.pos[v * 3 + 1].toFixed(4)},${m.pos[v * 3 + 2].toFixed(4)}`;
    if (at.has(k)) join(v, at.get(k)); else at.set(k, v);
  }
  for (let i = 0; i < m.idx.length; i += 3) join(m.idx[i], m.idx[i + 1]), join(m.idx[i], m.idx[i + 2]);
  const groups = new Map();
  for (let v = 0; v < nv; v++) { const r = find(v); if (!groups.has(r)) groups.set(r, []); groups.get(r).push(v); }
  return [...groups.values()];
}

/** @returns {{ stones: number, seated: number, most: number }} the stones lowered and the most any one was */
export function seatStones(meshes) {
  const sand = sandOf(meshes), out = { stones: 0, seated: 0, most: 0 };
  for (const m of meshes.filter((x) => x.kind === KIND_STONES)) {
    for (const s of stonesOf(m)) {
      out.stones++;
      let gap = Infinity, lo = Infinity, hi = -Infinity;
      for (const v of s) {
        const x = m.pos[v * 3], y = m.pos[v * 3 + 1], z = m.pos[v * 3 + 2], g = sand(x, y, z);
        lo = Math.min(lo, y), hi = Math.max(hi, y);
        if (g !== null) gap = Math.min(gap, y - g);
      }
      // (a gap over a hand's width is ground inside the rock under a stone that is in the rock itself: left there)
      if (!(gap > 0) || gap > REACH) continue;
      const drop = gap + SINK * (hi - lo);
      for (const v of s) m.pos[v * 3 + 1] -= drop;
      out.seated++, out.most = Math.max(out.most, drop);
    }
  }
  return out;
}

/** a packed canyon ('MRB2') with its stones seated: the stones' vertices quantized again over their new box, every
 * other byte as it was */
export async function seatPacked(buf) {
  await MeshoptDecoder.ready, await MeshoptEncoder.ready;
  const STRIDE = 28, dv = new DataView(buf.buffer, buf.byteOffset, buf.byteLength);
  let at = 0;
  const u32 = () => { const v = dv.getUint32(at, true); at += 4; return v; };
  if (u32() !== 0x3242524d) throw new Error('seat-stones: not an MRB2 canyon');
  const count = u32(), recs = [];
  for (let m = 0; m < count; m++) {
    const head = at, kind = u32(), nv = u32(), ni = u32();
    const f = (o) => dv.getFloat32(head + o, true), lo = [f(20), f(24), f(28)], step = [f(32), f(36), f(40)];
    at = head + 44;
    const vlen = u32(), ilen = u32(), isize = u32();
    const venc = buf.subarray(at, at + vlen); at += vlen + ((4 - (vlen % 4)) % 4);
    const ienc = buf.subarray(at, at + ilen); at += ilen + ((4 - (ilen % 4)) % 4);
    const rec = { head: buf.subarray(head, head + 56), kind, nv, ni, isize, venc, ienc, lo, step };
    if (kind === KIND_WALL || kind === KIND_SAND || kind === KIND_STONES) {
      const vb = new Uint8Array(nv * STRIDE), ib = new Uint8Array(ni * isize);
      MeshoptDecoder.decodeVertexBuffer(vb, nv, STRIDE, venc);
      MeshoptDecoder.decodeIndexBuffer(ib, ni, isize, ienc);
      const u16 = new Uint16Array(vb.buffer), pos = new Float32Array(nv * 3);
      for (let v = 0; v < nv; v++) for (let k = 0; k < 3; k++) pos[v * 3 + k] = lo[k] + u16[v * (STRIDE / 2) + k] * step[k];
      Object.assign(rec, { vb, pos, idx: isize === 2 ? Uint32Array.from(new Uint16Array(ib.buffer)) : new Uint32Array(ib.buffer) });
    }
    recs.push(rec);
  }
  const tail = buf.subarray(at), report = seatStones(recs.filter((r) => r.pos));
  const parts = [buf.subarray(0, 8)];
  for (const r of recs) {
    if (r.kind !== KIND_STONES) { parts.push(r.head, r.venc, Buffer.alloc((4 - (r.venc.length % 4)) % 4), r.ienc, Buffer.alloc((4 - (r.ienc.length % 4)) % 4)); continue; }
    const lo = [Infinity, Infinity, Infinity], hi = [-Infinity, -Infinity, -Infinity];
    for (let v = 0; v < r.nv; v++) for (let k = 0; k < 3; k++) { lo[k] = Math.min(lo[k], r.pos[v * 3 + k]); hi[k] = Math.max(hi[k], r.pos[v * 3 + k]); }
    const step = lo.map((l, k) => Math.max(hi[k] - l, 1e-6) / 65535), u16 = new Uint16Array(r.vb.buffer);
    for (let v = 0; v < r.nv; v++) for (let k = 0; k < 3; k++) u16[v * (STRIDE / 2) + k] = Math.round((r.pos[v * 3 + k] - lo[k]) / step[k]);
    const venc = MeshoptEncoder.encodeVertexBufferLevel(r.vb, r.nv, STRIDE, 3, 1);
    const head = Buffer.from(r.head), hv = new DataView(head.buffer, head.byteOffset, head.byteLength);
    [...lo, ...step].forEach((x, i) => hv.setFloat32(20 + i * 4, x, true));
    hv.setUint32(44, venc.length, true);
    parts.push(head, Buffer.from(venc), Buffer.alloc((4 - (venc.length % 4)) % 4), r.ienc, Buffer.alloc((4 - (r.ienc.length % 4)) % 4));
  }
  parts.push(tail);
  return { buf: Buffer.concat(parts), report };
}

if (process.argv[1] && resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  for (const f of process.argv.slice(2)) {
    const { buf, report } = await seatPacked(readFileSync(resolve(f)));
    writeFileSync(resolve(f), buf);
    console.log(`seat-stones: ${f}: ${report.seated} of ${report.stones} stones lowered (at most ${(report.most * 100).toFixed(1)} cm)`);
  }
}
