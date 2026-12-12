#!/usr/bin/env node
// make-real-trees.mjs: the world's trees (assets/models/flora_<species>.glb) from EZ-Tree (MIT) with CC0 bark and leaf
// photographs (ambientCG, Poly Haven; see CREDITS and tools/eztree/configs/ember-*.json for each one's sources).
//
// tools/eztree/gen.mjs grows each species from its config into out/eztree/ember-<species>/ (a mesh with a bark and a
// leaves primitive, the bark's colour map graded, the leaf card composed from cut-out leaf photographs). This splits it
// into the two nodes world.c's flora reads (Trunk: the bark, solid; Crown: the leaf cards, alpha-tested, two-sided), adds
// the bark's own normal map (the same ambientCG set's NormalGL) so the furrows catch the low sun, and writes the glb;
// tools/make-foliage-lods.mjs then adds the crowns' far levels (CrownMid, CrownFar). Run:
//   (cd games/emberthrone/tools/eztree && npm ci && for s in oak birch aspen willow pine fir windswept deepwood; do node gen.mjs configs/ember-$s.json; done)
//   node games/emberthrone/tools/make-real-trees.mjs [species ...] && node games/emberthrone/tools/make-foliage-lods.mjs
import { readFileSync, writeFileSync, existsSync } from 'node:fs';
import { join, dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { execFileSync } from 'node:child_process';

const HERE = dirname(fileURLToPath(import.meta.url));
const ROOT = join(HERE, '..', '..', '..');
const GEN = join(ROOT, 'out', 'eztree');
const MOD = join(HERE, '..', 'assets', 'models');
const SPECIES = ['oak', 'birch', 'aspen', 'willow', 'pine', 'fir', 'windswept', 'deepwood'];

function readGlb(file) {
  const b = readFileSync(file), jl = b.readUInt32LE(12);
  const json = JSON.parse(b.toString('utf8', 20, 20 + jl));
  const bo = 20 + jl, bl = b.readUInt32LE(bo);
  return { json, bin: b.subarray(bo + 8, bo + 8 + bl) };
}
function writeGlb(file, json, bin) {
  let js = Buffer.from(JSON.stringify(json));
  js = Buffer.concat([js, Buffer.alloc((4 - (js.length % 4)) % 4, 0x20)]);
  const bp = Buffer.concat([bin, Buffer.alloc((4 - (bin.length % 4)) % 4)]);
  const h = Buffer.alloc(12), jh = Buffer.alloc(8), bh = Buffer.alloc(8);
  h.writeUInt32LE(0x46546c67, 0), h.writeUInt32LE(2, 4), h.writeUInt32LE(12 + 8 + js.length + 8 + bp.length, 8);
  jh.writeUInt32LE(js.length, 0), jh.writeUInt32LE(0x4e4f534a, 4);
  bh.writeUInt32LE(bp.length, 0), bh.writeUInt32LE(0x004e4942, 4);
  writeFileSync(file, Buffer.concat([h, jh, js, bh, bp]));
}

for (const sp of process.argv.slice(2).length ? process.argv.slice(2) : SPECIES) {
  const src = join(GEN, `ember-${sp}`, `ember-${sp}.glb`);
  if (!existsSync(src)) throw new Error(`${src} missing: run tools/eztree/gen.mjs configs/ember-${sp}.json first`);
  const cfg = JSON.parse(readFileSync(join(HERE, 'eztree', 'configs', `ember-${sp}.json`), 'utf8'));
  const { json, bin } = readGlb(src);
  const prims = json.meshes[0].primitives;
  const bark = prims.find((p) => json.materials[p.material].name === 'bark'), leaves = prims.find((p) => json.materials[p.material].name === 'leaves');
  // the bark's normal map: the ambientCG set beside its colour map, resized to 512
  let extra = Buffer.alloc(0);
  const nrmSrc = resolve(join(HERE, 'eztree', 'configs'), cfg.bark.texture).replace(/_Color\.jpg$/, '_NormalGL.jpg');
  if (existsSync(nrmSrc)) {
    const png = execFileSync('magick', [nrmSrc, '-resize', '512x512', '-strip', 'png:-'], { maxBuffer: 1 << 26 });
    const pad = (4 - (bin.length % 4)) % 4;
    json.bufferViews.push({ buffer: 0, byteOffset: bin.length + pad, byteLength: png.length });
    json.images.push({ name: 'bark_normal', bufferView: json.bufferViews.length - 1, mimeType: 'image/png' });
    json.textures.push({ sampler: 0, source: json.images.length - 1, name: 'bark_normal' });
    json.materials[bark.material].normalTexture = { index: json.textures.length - 1 };
    extra = Buffer.concat([Buffer.alloc(pad), png]);
  }
  json.materials[bark.material].pbrMetallicRoughness.roughnessFactor = 0.95;
  json.materials[leaves.material].pbrMetallicRoughness.roughnessFactor = 0.8;
  json.meshes = [{ name: 'Trunk', primitives: [bark] }, { name: 'Crown', primitives: [leaves] }];
  json.nodes = [{ name: 'Trunk', mesh: 0 }, { name: 'Crown', mesh: 1 }];
  json.scenes = [{ nodes: [0, 1] }];
  json.asset.generator = 'emberthrone make-real-trees (EZ-Tree)';
  const out = Buffer.concat([bin, extra]);
  json.buffers = [{ byteLength: out.length + ((4 - (out.length % 4)) % 4) }];
  writeGlb(join(MOD, `flora_${sp}.glb`), json, out);
  const tri = (p) => json.accessors[p.indices].count / 3;
  console.log(`flora_${sp}.glb: ${cfg.height} m, trunk ${tri(bark)} triangles, crown ${tri(leaves)}`);
}
