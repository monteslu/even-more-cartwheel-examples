#!/usr/bin/env node
// make-real-village.mjs: the village kit's building pieces (assets/models/village.glb: wall, window, roof, gable; their
// shapes from tools/make-stylized.mjs) dressed in CC0 photo-scanned materials (Poly Haven; see CREDITS) in place of the
// kit's painted tiling sets: rubble stone for the walls, weathered lime plaster, old timber for the beams and frames,
// clay roof tiles. Each map is the Poly Haven 1k set (colour and +Y normal), the colour graded toward the game's
// palette and multiplied by a share of its ambient occlusion; the meshes, their uvs and every other byte of the glb are
// kept. The sources are fetched once into out/village-src (not committed). Run:
//   node games/emberthrone/tools/make-real-village.mjs
import { readFileSync, writeFileSync, existsSync, mkdirSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { execFileSync } from 'node:child_process';

const HERE = dirname(fileURLToPath(import.meta.url));
const ROOT = join(HERE, '..', '..', '..');
const SRC = join(ROOT, 'out', 'village-src');
const FILE = join(HERE, '..', 'assets', 'models', 'village.glb');
mkdirSync(SRC, { recursive: true });
// the kit's material -> the Poly Haven set, and a grade (ImageMagick -modulate brightness,saturation,hue)
const SETS = {
  MI_UnevenBrick: { ph: 'stone_wall_04', modulate: '96,85,100' },
  MI_Plaster: { ph: 'worn_mossy_plasterwall', modulate: '100,80,100' },
  MI_WoodTrim: { ph: 'weathered_brown_planks', modulate: '90,90,100' },
  MI_RoundTiles: { ph: 'clay_roof_tiles_02', modulate: '92,85,100' },
};

async function get(url, file) {
  if (existsSync(file)) return;
  const r = await fetch(url);
  if (!r.ok) throw new Error(`${url}: HTTP ${r.status}`);
  writeFileSync(file, Buffer.from(await r.arrayBuffer()));
}
async function maps(ph) {
  const d = join(SRC, ph);
  mkdirSync(d, { recursive: true });
  const o = {};
  for (const [k, s] of Object.entries({ color: 'diff', normal: 'nor_gl', ao: 'ao' })) {
    o[k] = join(d, `${s}.png`);
    try { await get(`https://dl.polyhaven.org/file/ph-assets/Textures/png/1k/${ph}/${ph}_${s}_1k.png`, o[k]); } catch (e) { if (k === 'ao') { o.ao = null; continue; } throw e; }
  }
  return o;
}
const magick = (...a) => execFileSync('magick', a, { maxBuffer: 1 << 28 });

const b = readFileSync(FILE), jl = b.readUInt32LE(12);
const json = JSON.parse(b.toString('utf8', 20, 20 + jl));
const bo = 20 + jl, bin = b.subarray(bo + 8, bo + 8 + b.readUInt32LE(bo));
// the new image bytes by image index
const replace = new Map();
for (const m of json.materials) {
  const S = SETS[m.name];
  if (!S) continue;
  const ci = json.textures[m.pbrMetallicRoughness.baseColorTexture.index].source, ni = json.textures[m.normalTexture.index].source;
  if (replace.has(ci)) continue;
  const f = await maps(S.ph);
  const colour = f.ao
    ? magick(f.color, f.ao, '-compose', 'multiply', '-define', 'compose:args=60', '-composite', '-modulate', S.modulate, '-depth', '8', '-strip', 'png:-')
    : magick(f.color, '-modulate', S.modulate, '-depth', '8', '-strip', 'png:-');
  replace.set(ci, colour), replace.set(ni, magick(f.normal, '-depth', '8', '-strip', 'png:-'));
  m.pbrMetallicRoughness.roughnessFactor = m.name === 'MI_RoundTiles' ? 0.75 : 0.9;
  console.log(`${m.name}: Poly Haven ${S.ph}`);
}
// a new binary chunk: every buffer view copied, the replaced images' views pointing at their new bytes
const parts = [];
let off = 0;
const views = json.bufferViews.map((v, i) => {
  const img = json.images.findIndex((im) => im.bufferView === i);
  const bytes = img >= 0 && replace.has(img) ? replace.get(img) : bin.subarray(v.byteOffset || 0, (v.byteOffset || 0) + v.byteLength);
  const pad = (4 - (off % 4)) % 4;
  if (pad) parts.push(Buffer.alloc(pad)), (off += pad);
  const nv = { ...v, byteOffset: off, byteLength: bytes.length };
  parts.push(bytes), (off += bytes.length);
  return nv;
});
json.bufferViews = views;
for (const im of json.images) if (replace.has(json.images.indexOf(im))) im.mimeType = 'image/png';
const nb = Buffer.concat([...parts, Buffer.alloc((4 - (off % 4)) % 4)]);
json.buffers = [{ byteLength: nb.length }];
let js = Buffer.from(JSON.stringify(json));
js = Buffer.concat([js, Buffer.alloc((4 - (js.length % 4)) % 4, 0x20)]);
const h = Buffer.alloc(12), jh = Buffer.alloc(8), bh = Buffer.alloc(8);
h.writeUInt32LE(0x46546c67, 0), h.writeUInt32LE(2, 4), h.writeUInt32LE(12 + 8 + js.length + 8 + nb.length, 8);
jh.writeUInt32LE(js.length, 0), jh.writeUInt32LE(0x4e4f534a, 4);
bh.writeUInt32LE(nb.length, 0), bh.writeUInt32LE(0x004e4942, 4);
writeFileSync(FILE, Buffer.concat([h, jh, js, bh, nb]));
console.log(`village.glb: ${(nb.length / 1048576).toFixed(1)} MB`);
