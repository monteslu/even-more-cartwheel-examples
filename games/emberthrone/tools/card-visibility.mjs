// card-visibility.mjs: how much of each leaf card of a primitive is seen from outside the plant, for
// make-foliage-lods.mjs. A card's score is the share of rays that leave it unblocked: from points on the card where its
// leaf texture is solid (alpha at or over the material's cutoff), towards directions all round the plant from a little
// under the horizon to high above it (how a camera on the ground and on a slope sees a bush or a crown), each ray tested
// against every other card of the plant at the texel it would hit (a ray through a gap between the leaves of a card goes
// on). The cards seen least are the ones a coarser level can drop without opening a hole: from afar a bush or a crown
// shows its silhouette and what is right under it, and the cards behind them are hidden however near they lie to the
// rim (a card near the middle of the bounds can be what fills a hollow under the bush's skirt, where an "outermost
// first" order dropped it).
import { inflateSync } from 'node:zlib';

// RGBA PNG (8-bit, colour type 6) to its alpha channel
function pngAlpha(buf) {
  let w = 0, h = 0, type = 0, depth = 0;
  const idat = [];
  for (let p = 8; p < buf.length;) {
    const len = buf.readUInt32BE(p), kind = buf.toString('latin1', p + 4, p + 8), data = buf.subarray(p + 8, p + 8 + len);
    if (kind === 'IHDR') w = data.readUInt32BE(0), h = data.readUInt32BE(4), depth = data[8], type = data[9];
    if (kind === 'IDAT') idat.push(data);
    p += 12 + len;
  }
  if (depth !== 8 || type !== 6) throw new Error(`card-visibility: a leaf texture must be 8-bit RGBA (depth ${depth}, type ${type})`);
  const bpp = 4, stride = w * bpp, raw = inflateSync(Buffer.concat(idat)), a = new Uint8Array(w * h);
  let prev = Buffer.alloc(stride), cur = Buffer.alloc(stride);
  for (let y = 0; y < h; y++) {
    const f = raw[y * (stride + 1)], row = raw.subarray(y * (stride + 1) + 1, (y + 1) * (stride + 1));
    for (let i = 0; i < stride; i++) {
      const l = i >= bpp ? cur[i - bpp] : 0, up = prev[i], c = i >= bpp ? prev[i - bpp] : 0;
      let v = row[i];
      if (f === 1) v += l; else if (f === 2) v += up; else if (f === 3) v += (l + up) >> 1;
      else if (f === 4) { const pp = l + up - c, pa = Math.abs(pp - l), pb = Math.abs(pp - up), pc = Math.abs(pp - c); v += pa <= pb && pa <= pc ? l : pb <= pc ? up : c; }
      cur[i] = v & 255;
    }
    for (let x = 0; x < w; x++) a[y * w + x] = cur[x * 4 + 3];
    [prev, cur] = [cur, prev];
  }
  return { w, h, a };
}

function accessorData(json, bin, i) {
  const acc = json.accessors[i], v = json.bufferViews[acc.bufferView];
  const n = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4 }[acc.type] * acc.count;
  const T = { 5126: Float32Array, 5123: Uint16Array, 5125: Uint32Array }[acc.componentType];
  const off = (v.byteOffset || 0) + (acc.byteOffset || 0);
  if (v.byteStride && v.byteStride !== T.BYTES_PER_ELEMENT * (n / acc.count)) throw new Error('card-visibility: interleaved attributes');
  return new T(bin.buffer.slice(bin.byteOffset + off, bin.byteOffset + off + n * T.BYTES_PER_ELEMENT));
}

// a primitive's triangles with their uvs and its texture's alpha: what blocks a ray
function surface(json, bin, prim) {
  const pos = accessorData(json, bin, prim.attributes.POSITION), uv = accessorData(json, bin, prim.attributes.TEXCOORD_0);
  const idx = accessorData(json, bin, prim.indices);
  const mat = json.materials[prim.material] || {};
  const ti = mat.pbrMetallicRoughness && mat.pbrMetallicRoughness.baseColorTexture;
  let alpha = null;
  if (ti && mat.alphaMode === 'MASK') {
    const im = json.images[json.textures[ti.index].source], v = json.bufferViews[im.bufferView];
    alpha = pngAlpha(Buffer.from(bin.buffer, bin.byteOffset + (v.byteOffset || 0), v.byteLength));
  }
  return { pos, uv, idx, alpha, cut: Math.round(255 * (mat.alphaCutoff ?? 0.5)) };
}
const solid = (s, u, v) => {
  if (!s.alpha) return true;
  const { w, h, a } = s.alpha;
  u -= Math.floor(u), v -= Math.floor(v);
  return a[Math.min(h - 1, Math.floor(v * h)) * w + Math.min(w - 1, Math.floor(u * w))] >= s.cut;
};

// directions round the plant: 24 azimuths at elevations from 10 degrees under the horizon to 60 over it
function directions() {
  const out = [];
  for (const el of [-10, 5, 20, 40, 60])
    for (let k = 0; k < 24; k++) {
      const az = (k + (el / 20) % 1) * Math.PI * 2 / 24, e = el * Math.PI / 180;
      out.push([Math.cos(e) * Math.cos(az), Math.sin(e), Math.cos(e) * Math.sin(az)]);
    }
  return out;
}

/**
 * Each card's seen share. `cards` is the primitive's card list ({ tris } over its own index list); `surfaces` every
 * primitive that can block a ray (the primitive itself first). Returns a Float64Array, a score a card.
 */
export function cardVisibility(json, bin, prim, cards, others = []) {
  const own = surface(json, bin, prim), all = [own, ...others.map((p) => surface(json, bin, p))];
  // every blocking triangle, flattened: vertices, uvs, the surface it belongs to, the card (own surface only)
  const triCard = new Int32Array(own.idx.length / 3).fill(-1);
  cards.forEach((cd, i) => { for (const t of cd.tris) triCard[t] = i; });
  const T = [];
  all.forEach((s, si) => {
    for (let t = 0; t < s.idx.length / 3; t++) {
      const v = [0, 1, 2].map((k) => s.idx[3 * t + k]);
      T.push({ s, card: si === 0 ? triCard[t] : -1, p: v.map((i) => [s.pos[3 * i], s.pos[3 * i + 1], s.pos[3 * i + 2]]), uv: v.map((i) => [s.uv[2 * i], s.uv[2 * i + 1]]) });
    }
  });
  // a uniform grid over the triangles' bounds, for the ray walk
  let lo = [Infinity, Infinity, Infinity], hi = [-Infinity, -Infinity, -Infinity];
  for (const t of T) for (const p of t.p) for (let k = 0; k < 3; k++) lo[k] = Math.min(lo[k], p[k]), hi[k] = Math.max(hi[k], p[k]);
  const N = 16, size = hi.map((h, k) => (h - lo[k]) / N || 1e-6), grid = new Map();
  const cell = (x, y, z) => (x * N + y) * N + z;
  T.forEach((t, ti) => {
    const a = [0, 1, 2].map((k) => Math.max(0, Math.min(N - 1, Math.floor((Math.min(...t.p.map((p) => p[k])) - lo[k]) / size[k]))));
    const b = [0, 1, 2].map((k) => Math.max(0, Math.min(N - 1, Math.floor((Math.max(...t.p.map((p) => p[k])) - lo[k]) / size[k]))));
    for (let x = a[0]; x <= b[0]; x++) for (let y = a[1]; y <= b[1]; y++) for (let z = a[2]; z <= b[2]; z++) {
      const c = cell(x, y, z);
      if (!grid.has(c)) grid.set(c, []);
      grid.get(c).push(ti);
    }
  });
  // does a ray from o along d hit a solid texel of a triangle other than card `skip`'s? (Moller-Trumbore, grid DDA)
  const blocked = (o, d, skip) => {
    let [x, y, z] = [0, 1, 2].map((k) => Math.max(0, Math.min(N - 1, Math.floor((o[k] - lo[k]) / size[k]))));
    const step = d.map((v) => (v > 0 ? 1 : v < 0 ? -1 : 0));
    const tMax = [0, 1, 2].map((k) => (d[k] ? ((lo[k] + ([x, y, z][k] + (step[k] > 0 ? 1 : 0)) * size[k]) - o[k]) / d[k] : Infinity));
    const tDelta = [0, 1, 2].map((k) => (d[k] ? size[k] / Math.abs(d[k]) : Infinity));
    const seen = new Set();
    for (;;) {
      for (const ti of grid.get(cell(x, y, z)) || []) {
        if (seen.has(ti)) continue;
        seen.add(ti);
        const t = T[ti];
        if (t.card === skip && skip >= 0) continue;
        const [p0, p1, p2] = t.p;
        const e1 = [p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]], e2 = [p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2]];
        const pv = [d[1] * e2[2] - d[2] * e2[1], d[2] * e2[0] - d[0] * e2[2], d[0] * e2[1] - d[1] * e2[0]];
        const det = e1[0] * pv[0] + e1[1] * pv[1] + e1[2] * pv[2];
        if (Math.abs(det) < 1e-12) continue;
        const inv = 1 / det, tv = [o[0] - p0[0], o[1] - p0[1], o[2] - p0[2]];
        const u = (tv[0] * pv[0] + tv[1] * pv[1] + tv[2] * pv[2]) * inv;
        if (u < 0 || u > 1) continue;
        const qv = [tv[1] * e1[2] - tv[2] * e1[1], tv[2] * e1[0] - tv[0] * e1[2], tv[0] * e1[1] - tv[1] * e1[0]];
        const v = (d[0] * qv[0] + d[1] * qv[1] + d[2] * qv[2]) * inv;
        if (v < 0 || u + v > 1) continue;
        const dist = (e2[0] * qv[0] + e2[1] * qv[1] + e2[2] * qv[2]) * inv;
        if (dist <= 1e-4) continue;
        const w = 1 - u - v;
        if (solid(t.s, w * t.uv[0][0] + u * t.uv[1][0] + v * t.uv[2][0], w * t.uv[0][1] + u * t.uv[1][1] + v * t.uv[2][1])) return true;
      }
      const k = tMax[0] < tMax[1] ? (tMax[0] < tMax[2] ? 0 : 2) : tMax[1] < tMax[2] ? 1 : 2;
      if (k === 0) x += step[0]; else if (k === 1) y += step[1]; else z += step[2];
      if (x < 0 || y < 0 || z < 0 || x >= N || y >= N || z >= N) return false;
      tMax[k] += tDelta[k];
    }
  };
  const D = directions(), score = new Float64Array(cards.length);
  cards.forEach((cd, ci) => {
    let open = 0, rays = 0;
    for (const tri of cd.tris) {
      const vs = [0, 1, 2].map((k) => own.idx[3 * tri + k]);
      const P = vs.map((i) => [own.pos[3 * i], own.pos[3 * i + 1], own.pos[3 * i + 2]]), UV = vs.map((i) => [own.uv[2 * i], own.uv[2 * i + 1]]);
      // points on a 6 x 6 lattice of the triangle, where the leaf is solid
      for (let a = 0; a < 6; a++) for (let b = 0; a + b < 6; b++) {
        const u = (a + 1 / 3) / 6, v = (b + 1 / 3) / 6, w = 1 - u - v;
        if (!solid(own, w * UV[0][0] + u * UV[1][0] + v * UV[2][0], w * UV[0][1] + u * UV[1][1] + v * UV[2][1])) continue;
        const o = [0, 1, 2].map((k) => w * P[0][k] + u * P[1][k] + v * P[2][k]);
        for (const d of D) { rays++; if (!blocked(o, d, ci)) open++; }
      }
    }
    score[ci] = rays ? open / rays : 0;
  });
  return score;
}
