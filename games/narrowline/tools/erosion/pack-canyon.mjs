// The narrowline cart's canyon asset, packed: build-canyon.mjs writes the canyon in floats (tools/erosion/out/
// canyon-raw.bin, 'MRB1'); this writes it as the cart loads it ('MRB2', games/narrowline/assets/canyon.bin): each
// mesh's vertices quantized (the position in 16 bits a coordinate over the mesh's box, the normal octahedral in two
// 16-bit numbers, the light and its lobe in half floats: 28 bytes a vertex for 52) and coded with meshoptimizer's
// vertex and index codecs (src/asset.c decodes them), the stones first seated in the sand (seat-stones.mjs); everything
// after the meshes as it was.
//   node games/narrowline/tools/erosion/pack-canyon.mjs [raw.bin] [out.bin]
import { readFileSync, writeFileSync } from 'node:fs';
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { MeshoptEncoder } from 'meshoptimizer';
import { seatStones } from './seat-stones.mjs';

await MeshoptEncoder.ready;
const STRIDE = 28;

const f32 = new Float32Array(1), u32v = new Uint32Array(f32.buffer);
function half(v) {
  f32[0] = v;
  const x = u32v[0], sign = (x >>> 16) & 0x8000, mant = x & 0x7fffff, e = ((x >>> 23) & 0xff) - 127 + 15;
  if (e <= 0) return sign;
  if (e >= 31) return sign | 0x7bff;
  // (rounded to the nearest half, not cut: the light's levels are read back as they were to a part in two thousand)
  let h = sign | (e << 10) | (mant >>> 13);
  if (mant & 0x1000) h++;
  return h;
}
const snorm = v => Math.max(-32767, Math.min(32767, Math.round(v * 32767)));
function octahedral(x, y, z) {
  const l = Math.abs(x) + Math.abs(y) + Math.abs(z) || 1;
  let u = x / l, v = y / l;
  if (z < 0) { const a = (1 - Math.abs(v)) * (u >= 0 ? 1 : -1), b = (1 - Math.abs(u)) * (v >= 0 ? 1 : -1); u = a; v = b; }
  return [snorm(u), snorm(v)];
}

/** @param {Buffer} raw an 'MRB1' canyon @returns {Buffer} the same canyon as 'MRB2' */
export function packCanyon(raw) {
  const dv = new DataView(raw.buffer, raw.byteOffset, raw.byteLength);
  let at = 0;
  const u32 = () => { const v = dv.getUint32(at, true); at += 4; return v; };
  const floats = n => { const a = new Float32Array(raw.buffer.slice(raw.byteOffset + at, raw.byteOffset + at + n * 4)); at += n * 4; return a; };
  if (u32() !== 0x3142524d) throw new Error('pack-canyon: not an MRB1 canyon');
  const count = u32(), parts = [];
  const head = new Uint32Array([0x3242524d, count]);
  parts.push(Buffer.from(head.buffer));
  let before = 0, after = 0;
  const meshes = [];
  for (let m = 0; m < count; m++) {
    const kind = u32(), nv = u32(), ni = u32(), span = floats(2);
    const pos = floats(nv * 3), nor = floats(nv * 3), light = floats(nv * 3), lobe = floats(nv * 4);
    const idx = new Uint32Array(raw.buffer.slice(raw.byteOffset + at, raw.byteOffset + at + ni * 4));
    at += ni * 4;
    meshes.push({ kind, nv, ni, span, pos, nor, light, lobe, idx });
  }
  // (the stones seated in the sand the player sees: seat-stones.mjs)
  const seated = seatStones(meshes);
  console.log(`pack-canyon: ${seated.seated} of ${seated.stones} stones lowered into the sand (at most ${(seated.most * 100).toFixed(1)} cm)`);
  for (const { kind, nv, ni, span, pos, nor, light, lobe, idx } of meshes) {
    // (the triangles in the order the GPU's vertex cache likes, the vertices in the order they are first used: the
    // codecs code that order best; nothing in the cart reads either order)
    const [remap] = MeshoptEncoder.reorderMesh(idx, true, false), order = new Uint32Array(nv);
    for (let v = 0; v < nv; v++) order[remap[v]] = v;
    const lo = [Infinity, Infinity, Infinity], hi = [-Infinity, -Infinity, -Infinity];
    for (let v = 0; v < nv; v++) for (let k = 0; k < 3; k++) { lo[k] = Math.min(lo[k], pos[v * 3 + k]); hi[k] = Math.max(hi[k], pos[v * 3 + k]); }
    const step = lo.map((l, k) => Math.max(hi[k] - l, 1e-6) / 65535);
    const vb = new ArrayBuffer(nv * STRIDE), u16 = new Uint16Array(vb), i16 = new Int16Array(vb), W = STRIDE / 2;
    for (let n = 0; n < nv; n++) {
      const v = order[n], o = n * W;
      for (let k = 0; k < 3; k++) u16[o + k] = Math.round((pos[v * 3 + k] - lo[k]) / step[k]);
      const [ox, oy] = octahedral(nor[v * 3], nor[v * 3 + 1], nor[v * 3 + 2]);
      i16[o + 4] = ox, i16[o + 5] = oy;
      for (let k = 0; k < 3; k++) u16[o + 6 + k] = half(light[v * 3 + k]);
      for (let k = 0; k < 4; k++) u16[o + 10 + k] = half(lobe[v * 4 + k]);
    }
    const venc = MeshoptEncoder.encodeVertexBufferLevel(new Uint8Array(vb), nv, STRIDE, 3, 1);
    const isize = nv <= 65536 ? 2 : 4, ib = isize === 2 ? Uint16Array.from(idx) : idx;
    const ienc = MeshoptEncoder.encodeIndexBuffer(new Uint8Array(ib.buffer, ib.byteOffset, ib.byteLength), ni, isize);
    const pad = n => (4 - (n % 4)) % 4;
    const rec = new ArrayBuffer(4 * 3 + 4 * 2 + 4 * 6 + 4 * 3), rv = new DataView(rec);
    [kind, nv, ni].forEach((v, i) => rv.setUint32(i * 4, v, true));
    [span[0], span[1], ...lo, ...step].forEach((v, i) => rv.setFloat32(12 + i * 4, v, true));
    [venc.length, ienc.length, isize].forEach((v, i) => rv.setUint32(44 + i * 4, v, true));
    parts.push(Buffer.from(rec), Buffer.from(venc), Buffer.alloc(pad(venc.length)), Buffer.from(ienc), Buffer.alloc(pad(ienc.length)));
    before += nv * 52 + ni * 4, after += venc.length + ienc.length;
  }
  parts.push(raw.subarray(at));
  const out = Buffer.concat(parts);
  console.log(`pack-canyon: meshes ${(before / 1048576).toFixed(1)} MB -> ${(after / 1048576).toFixed(1)} MB; the asset ${(raw.length / 1048576).toFixed(1)} -> ${(out.length / 1048576).toFixed(1)} MB`);
  return out;
}

if (process.argv[1] && resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  const HERE = dirname(fileURLToPath(import.meta.url));
  const [inArg, outArg] = process.argv.slice(2);
  const raw = readFileSync(resolve(inArg ?? resolve(HERE, 'out/canyon-raw.bin')));
  writeFileSync(resolve(outArg ?? resolve(HERE, '../../assets/canyon.bin')), packCanyon(raw));
}
