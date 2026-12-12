#!/usr/bin/env node
// make-foliage-lods.mjs: authored far levels of detail for the bushes (assets/models/bush.glb, bush_flowers.glb) and
// the trees' crowns (assets/models/flora_*.glb).
//
// A bush is 450 leaf cards round a blob, each card the whole leaf sheet (about 30 leaves, alpha-tested). Near the eye
// every card shows; past the Bushes layer's lod_distance a bush is a few dozen pixels across and the cards inside it
// sit behind the outer ones, but the GPU still tests every card's every fragment (and the depth prepass once more), so
// a field of far bushes cost more than the near ones (tests/emberthrone-perf: 4.6 ms of the wood's 6.4 ms of bushes on
// the reference GPU were bushes past 25 m). Each level here draws only the cards seen most from outside the bush
// (card-visibility.mjs; the outermost first among equals), the same vertices, an index list of their
// own (extras.cw_lods, the engine's glTF LOD chain; the .cwimport beside each file keeps cwpack from reordering the
// vertices or simplifying the cards). The near level is the kit's mesh as it was.
//
// Idempotent: run it again and the levels are written afresh from the near level.
//
// The trees (world.c build_flora) draw each crown in full to FLORA_MID, a CrownMid mesh from there to FLORA_NEAR and a
// CrownFar mesh from there out to FLORA_FAR; the kit has neither, so every level was the full crown (960 leaf cards on an
// oak). Each flora file gets both here: the crown's cards seen most from outside (CROWN_LEVELS), the same vertices and material, each a
// mesh and node of its own.
//
//   node games/emberthrone/tools/make-foliage-lods.mjs [flora_birch ...]
import { readFileSync, writeFileSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { cardVisibility } from './card-visibility.mjs';

const MODELS = process.env.MODELS_DIR || join(dirname(fileURLToPath(import.meta.url)), '..', 'assets', 'models');
// the share of cards each far level keeps (seen most first), and the screen error the engine reads for each
// (main.cwscene Bushes: the first from 25 m, still casting, the second from 40 m)
const LEVELS = [{ keep: 0.75, error: 0.05 }, { keep: 0.15, error: 0.1 }];
// the crowns' levels past the near one (world.c: CrownMid from FLORA_MID, CrownFar from FLORA_NEAR): the share of cards each keeps
const CROWN_LEVELS = [{ name: 'CrownMid', keep: 0.5 }, { name: 'CrownFar', keep: 0.25 }];
const FLORA = ['flora_oak', 'flora_birch', 'flora_aspen', 'flora_willow', 'flora_pine', 'flora_fir', 'flora_windswept', 'flora_deepwood'];

function readGlb(file) {
  const b = readFileSync(file);
  if (b.readUInt32LE(0) !== 0x46546c67) throw new Error(`${file}: not a GLB`);
  const jl = b.readUInt32LE(12), json = JSON.parse(b.subarray(20, 20 + jl).toString('utf8'));
  const bo = 20 + jl, bl = b.readUInt32LE(bo);
  return { json, bin: Buffer.from(b.subarray(bo + 8, bo + 8 + bl)) };
}
function writeGlb(file, json, bin) {
  const js = Buffer.from(JSON.stringify(json), 'utf8');
  const jp = Buffer.concat([js, Buffer.alloc((4 - (js.length % 4)) % 4, 0x20)]);
  const bp = Buffer.concat([bin, Buffer.alloc((4 - (bin.length % 4)) % 4)]);
  const head = Buffer.alloc(12), jh = Buffer.alloc(8), bh = Buffer.alloc(8);
  head.writeUInt32LE(0x46546c67, 0), head.writeUInt32LE(2, 4), head.writeUInt32LE(12 + 8 + jp.length + 8 + bp.length, 8);
  jh.writeUInt32LE(jp.length, 0), jh.writeUInt32LE(0x4e4f534a, 4);
  bh.writeUInt32LE(bp.length, 0), bh.writeUInt32LE(0x004e4942, 4);
  writeFileSync(file, Buffer.concat([head, jh, jp, bh, bp]));
}
function accessor(json, bin, i) {
  const a = json.accessors[i], v = json.bufferViews[a.bufferView];
  const n = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4 }[a.type] * a.count;
  const T = { 5126: Float32Array, 5123: Uint16Array, 5125: Uint32Array }[a.componentType];
  const off = (v.byteOffset || 0) + (a.byteOffset || 0);
  return new T(bin.buffer.slice(bin.byteOffset + off, bin.byteOffset + off + n * T.BYTES_PER_ELEMENT));
}

// a primitive's cards (triangles that share vertices: each card two triangles over its own four), outermost first: by
// how far out each card's middle lies in the part's own bounds (an ellipsoid's radius, 1 at the bounds); the inner
// cards are the ones the outer hide
function outerCards(json, bin, prim, others = []) {
  const pos = accessor(json, bin, prim.attributes.POSITION), idx = accessor(json, bin, prim.indices);
  const pa = json.accessors[prim.attributes.POSITION];
  const c = [0, 1, 2].map((k) => (pa.min[k] + pa.max[k]) / 2), e = [0, 1, 2].map((k) => (pa.max[k] - pa.min[k]) / 2);
  const card = new Map(), cards = [];
  for (let t = 0; t < idx.length / 3; t++) {
    const vs = [idx[3 * t], idx[3 * t + 1], idx[3 * t + 2]];
    let k = vs.map((v) => card.get(v)).find((x) => x !== undefined);
    if (k === undefined) k = cards.push({ tris: [], verts: new Set() }) - 1;
    for (const v of vs) card.set(v, k), cards[k].verts.add(v);
    cards[k].tris.push(t);
  }
  for (const cd of cards) {
    const m = [0, 0, 0];
    for (const v of cd.verts) for (let k = 0; k < 3; k++) m[k] += pos[3 * v + k] / cd.verts.size;
    cd.r = Math.hypot(...m.map((x, k) => (x - c[k]) / (e[k] || 1)));
  }
  // the cards seen most from outside first (card-visibility.mjs), the outermost first among equals
  const seen = cardVisibility(json, bin, prim, cards, others);
  const order = cards.map((_, i) => i).sort((a, b) => seen[b] - seen[a] || cards[b].r - cards[a].r);
  // the index list of the outermost share of the cards, in the primitive's own order
  const subset = (share) => {
    const keep = new Set(order.slice(0, Math.max(1, Math.round(cards.length * share)))), out = [];
    cards.forEach((cd, i) => { if (keep.has(i)) for (const t of cd.tris) out.push(idx[3 * t], idx[3 * t + 1], idx[3 * t + 2]); });
    return idx instanceof Uint32Array ? new Uint32Array(out) : new Uint16Array(out);
  };
  return { count: cards.length, subset };
}
// appends an index list to the binary chunk: its accessor
function adder(json, ref) {
  return (arr) => {
    ref.bin = Buffer.concat([ref.bin, Buffer.alloc((4 - (ref.bin.length % 4)) % 4)]);
    const data = Buffer.from(arr.buffer, arr.byteOffset, arr.byteLength);
    json.bufferViews.push({ buffer: 0, byteOffset: ref.bin.length, byteLength: data.length, target: 34963 });
    ref.bin = Buffer.concat([ref.bin, data]);
    json.accessors.push({ bufferView: json.bufferViews.length - 1, componentType: arr instanceof Uint32Array ? 5125 : 5123, count: arr.length, type: 'SCALAR' });
    return json.accessors.length - 1;
  };
}
// a file this tool wrote before: what it appended (index lists, and a CrownFar mesh and node) is cut off again
function cutFrom(json, ref, accessorIds) {
  if (!accessorIds.length) return;
  const a0 = Math.min(...accessorIds), v0 = json.accessors[a0].bufferView;
  ref.bin = ref.bin.subarray(0, json.bufferViews[v0].byteOffset);
  json.accessors.length = a0, json.bufferViews.length = v0;
}
const save = (file, json, ref) => { json.buffers[0].byteLength = ref.bin.length + ((4 - (ref.bin.length % 4)) % 4); writeGlb(file, json, ref.bin); };

for (const name of []) { // (the bushes are Poly Haven scans now, tools/make-scans.sh: the engine's own levels)
  const file = join(MODELS, `${name}.glb`);
  const g = readGlb(file), json = g.json, ref = { bin: g.bin };
  cutFrom(json, ref, json.meshes.flatMap((m) => m.primitives.flatMap((p) => ((p.extras && p.extras.cw_lods) || []).map((l) => l.indices))));
  const add = adder(json, ref), report = [];
  for (const mesh of json.meshes)
    for (const prim of mesh.primitives) {
      if (prim.extras) delete prim.extras.cw_lods;
      const oc = outerCards(json, ref.bin, prim, mesh.primitives.filter((p) => p !== prim));
      // a part of few cards (the flowers on the flowering bush) keeps them all: its colour is what reads from afar
      if (oc.count < 100) { report.push(`${oc.count} cards kept`); continue; }
      prim.extras = { ...(prim.extras || {}), cw_lods: LEVELS.map((L) => ({ indices: add(oc.subset(L.keep)), error: L.error })) };
      report.push(`${oc.count} cards -> ${LEVELS.map((L) => Math.round(oc.count * L.keep)).join(', ')}`);
    }
  save(file, json, ref);
  console.log(`ok   ${name}: ${report.join('; ')}: ${file}`);
}

// EZ-Tree emits one strip of quads per branch section, with a duplicate
// vertex on the bark seam. Keep both ends, every major fork and the original
// seam UVs. The smallest terminal twigs sit inside the far leaf cards.
function distantBark(index) {
  const out = [];
  for (let i = 0; i < index.length;) {
    const base = index[i], width = index[i + 1] - base, sides = width - 1;
    if (sides < 3 || sides > 32) throw Error('Unexpected branch cross section');
    let length = 0;
    do {
      for (let j = 0; j < sides; j++) {
        const v = base + length * width + j;
        for (const k of [v, v + width, v + 1, v + 1, v + width, v + width + 1])
          if (index[i++] !== k) throw Error('Unexpected branch strip topology');
      }
      length++;
    } while (index[i] === base + length * width && index[i + 1] - index[i] === width);
    if (sides === 3 && length <= 3) continue;
    const slices = sides > 6 ? 5 : 3, step = sides > 6 ? 2 : 3;
    for (let j = 0; j < length; j += step) {
      const lo = base + j * width, hi = base + Math.min(j + step, length) * width;
      for (let k = 0; k < slices; k++) {
        const a = Math.round(k * sides / slices), b = Math.round((k + 1) * sides / slices);
        out.push(lo + a, hi + a, lo + b, lo + b, hi + a, hi + b);
      }
    }
  }
  return index.constructor.from(out);
}

const trees = process.argv.length > 2 ? process.argv.slice(2) : FLORA;
for (const name of trees) if (!FLORA.includes(name)) throw new Error(`unknown tree ${name}`);
for (const name of trees) {
  const file = join(MODELS, `${name}.glb`);
  const g = readGlb(file), json = g.json, ref = { bin: g.bin };
  // (appended last by this tool: their nodes, their meshes, their index lists)
  const mine = json.nodes.map((n, i) => (CROWN_LEVELS.some((L) => L.name === n.name) ? i : -1)).filter((i) => i >= 0);
  if (mine.length) {
    const fi = Math.min(...mine), mi = Math.min(...mine.map((i) => json.nodes[i].mesh));
    cutFrom(json, ref, json.meshes.slice(mi).flatMap((m) => m.primitives.map((p) => p.indices)));
    json.meshes.length = mi, json.nodes.length = fi;
    for (const sc of json.scenes) sc.nodes = sc.nodes.filter((n) => n < fi);
    for (const n of json.nodes) if (n.children) n.children = n.children.filter((c) => c < fi);
  }
  const ci = json.nodes.findIndex((n) => n.name === 'Crown');
  const crown = json.meshes[json.nodes[ci].mesh], prim = crown.primitives[0];
  const oc = outerCards(json, ref.bin, prim);
  for (const L of CROWN_LEVELS) {
    const lv = { ...prim, indices: adder(json, ref)(oc.subset(L.keep)) };
    delete lv.extras;
    json.meshes.push({ name: L.name, primitives: [lv] });
    const node = { ...json.nodes[ci], name: L.name, mesh: json.meshes.length - 1 };
    delete node.children;
    json.nodes.push(node);
    const root = json.scenes[json.scene || 0];
    if (root.nodes.includes(ci)) root.nodes.push(json.nodes.length - 1);
    else json.nodes.find((n) => (n.children || []).includes(ci)).children.push(json.nodes.length - 1);
  }
  const trunk = json.nodes.find(n => n.name === 'Trunk');
  const bark = json.meshes[trunk.mesh].primitives[0];
  const far = distantBark(accessor(json, ref.bin, bark.indices));
  json.meshes.push({ name: 'TrunkFar', primitives: [{ ...bark, indices: adder(json, ref)(far) }] });
  json.nodes.push({ name: 'TrunkFar', mesh: json.meshes.length - 1 });
  json.scenes[json.scene || 0].nodes.push(json.nodes.length - 1);
  console.log(name, 'distant bark triangles', far.length / 3);
  save(file, json, ref);
  console.log(`ok   ${name}: crown ${oc.count} cards, ${CROWN_LEVELS.map((L) => `${L.name} ${Math.round(oc.count * L.keep)}`).join(', ')}: ${file}`);
}
