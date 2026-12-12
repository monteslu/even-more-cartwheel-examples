// make-stylized.mjs: the world's stylized kit from CC0 packs by Quaternius (the Stylized Nature MegaKit, the Medieval
// Village MegaKit; see CREDITS), the same hand-painted look as the characters:
//   - the trees (flora_<species>.glb: a Trunk and a Crown node, as world.c's flora reads them)
//   - the boulders (rock.glb, rock_tall.glb): fitted to the old props' boxes, so the bodies world.c gives them and the
//     grounding and stones checks still hold
//   - the cliff pieces (cliff_a..c.glb: drawn only, stacked by world.c into cliff and canyon walls)
//   - the foliage the terrain scatters (bush, bush_flowers, fern, flowers_a, flowers_b, grass_tall, grass_wispy, plant)
//   - the buildings' materials (textures/<set>_c, _n, _orm.png) from the village kit's painted tiling sets
// The packs are downloaded by hand once into out/stylized-src/{nature,village} (their glTF/ and Textures/ folders; out/ is
// not committed). ImageMagick resizes and packs the textures. Run:
//   node games/emberthrone/tools/make-stylized.mjs [name ...]
import { readFileSync, writeFileSync, mkdirSync, existsSync, rmSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { execFileSync } from 'node:child_process';

const HERE = dirname(fileURLToPath(import.meta.url));
const ROOT = join(HERE, '..', '..', '..');
const SRC = process.env.STYLIZED_SRC || join(ROOT, 'out', 'stylized-src');
const ASSETS = join(HERE, '..', 'assets');
const MOD = join(ASSETS, 'models'), TEX = join(ASSETS, 'textures');
const TMP = join(ROOT, 'out', 'stylized-tmp');
mkdirSync(TMP, { recursive: true });
const NATURE = join(SRC, 'nature', 'glTF'), VILLAGE_TEX = join(SRC, 'village', 'Textures'), VILLAGE = join(SRC, 'village', 'glTF'), PROPS = join(SRC, 'props', 'Exports', 'glTF');
const only = process.argv.slice(2);
if (!only.length || only.some(name => name !== "flora_glowcap" && name !== "reeds")) {
  for (const d of [NATURE, VILLAGE_TEX, VILLAGE, PROPS]) if (!existsSync(d)) throw new Error(`${d} missing: unzip the Quaternius packs into ${SRC}/{nature,village} first`);
}

const magick = (...a) => execFileSync('magick', a, { stdio: ['ignore', 'ignore', 'inherit'] });
/** an image resized to fit `size` (and graded: -modulate brightness,saturation,hue and a colour multiply), as PNG bytes */
function image(path, size, grade = {}) {
  const out = join(TMP, `img-${Math.random().toString(36).slice(2)}.png`);
  const args = [path, '-resize', `${size}x${size}>`];
  if (grade.modulate) args.push('-modulate', grade.modulate.join(','));
  if (grade.mul) args.push('-channel', 'R', '-evaluate', 'multiply', String(grade.mul[0]), '-channel', 'G', '-evaluate', 'multiply', String(grade.mul[1]), '-channel', 'B', '-evaluate', 'multiply', String(grade.mul[2]), '+channel');
  args.push('-strip', out);
  magick(...args);
  const b = readFileSync(out);
  rmSync(out);
  return b;
}

// ── glTF in ─────────────────────────────────────────────────────────────
function readGltf(path) {
  const g = JSON.parse(readFileSync(path, 'utf8'));
  const bin = readFileSync(join(dirname(path), g.buffers[0].uri));
  const comps = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4 };
  g.read = (i) => {
    const a = g.accessors[i], bv = g.bufferViews[a.bufferView], n = comps[a.type];
    const size = { 5126: 4, 5125: 4, 5123: 2, 5121: 1 }[a.componentType];
    const stride = bv.byteStride || size * n, base = (bv.byteOffset || 0) + (a.byteOffset || 0);
    const out = new Float64Array(a.count * n);
    for (let k = 0; k < a.count; k++)
      for (let c = 0; c < n; c++) {
        const o = base + k * stride + c * size;
        let v = a.componentType === 5126 ? bin.readFloatLE(o) : a.componentType === 5125 ? bin.readUInt32LE(o) : a.componentType === 5123 ? bin.readUInt16LE(o) : bin.readUInt8(o);
        if (a.normalized) v /= a.componentType === 5123 ? 65535 : 255;
        out[k * n + c] = v;
      }
    return out;
  };
  return g;
}
/** the primitives of a glTF's first mesh: { pos, nrm, uv, col, idx, mat (the material json), img (its colour image file) } */
function prims(file, dir = NATURE) {
  const g = readGltf(join(dir, file + '.gltf'));
  const node = g.nodes.find((n) => n.mesh !== undefined);
  const ps = g.meshes[node.mesh].primitives.map((p) => {
    const m = g.materials[p.material];
    const img = (t) => { if (!t) return null; const u = g.images[g.textures[t.index].source].uri; return [join(dir, u), join(dir, '..', 'Textures', u), join(dir, '..', '..', 'Textures', u)].find(existsSync); }; // (the packs keep their textures beside the glTF or in a Textures folder up the tree)
    return {
      pos: g.read(p.attributes.POSITION), nrm: g.read(p.attributes.NORMAL), uv: p.attributes.TEXCOORD_0 !== undefined ? g.read(p.attributes.TEXCOORD_0) : null,
      col: p.attributes.COLOR_0 !== undefined ? g.read(p.attributes.COLOR_0) : null, colN: p.attributes.COLOR_0 !== undefined ? (g.accessors[p.attributes.COLOR_0].type === 'VEC4' ? 4 : 3) : 0,
      idx: g.read(p.indices), mat: m, img: img(m.pbrMetallicRoughness?.baseColorTexture), nimg: img(m.normalTexture),
    };
  });
  // the node's own transform baked in (scale, then the turn, then the move)
  const [qx, qy, qz, qw] = node.rotation || [0, 0, 0, 1], sc = node.scale || [1, 1, 1], tr = node.translation || [0, 0, 0];
  const rot = (v) => { const ix = qw * v[0] + qy * v[2] - qz * v[1], iy = qw * v[1] + qz * v[0] - qx * v[2], iz = qw * v[2] + qx * v[1] - qy * v[0], iw = -qx * v[0] - qy * v[1] - qz * v[2];
    return [ix * qw + iw * -qx + iy * -qz - iz * -qy, iy * qw + iw * -qy + iz * -qx - ix * -qz, iz * qw + iw * -qz + ix * -qy - iy * -qx]; };
  xform(ps, (p, n) => { const q = rot([p[0] * sc[0], p[1] * sc[1], p[2] * sc[2]]); return [[q[0] + tr[0], q[1] + tr[1], q[2] + tr[2]], rot([n[0] / sc[0], n[1] / sc[1], n[2] / sc[2]])]; });
  return ps;
}
function bounds(ps) {
  const lo = [1e9, 1e9, 1e9], hi = [-1e9, -1e9, -1e9];
  for (const p of ps) for (let i = 0; i < p.pos.length; i += 3) for (let c = 0; c < 3; c++) lo[c] = Math.min(lo[c], p.pos[i + c]), hi[c] = Math.max(hi[c], p.pos[i + c]);
  return { lo, hi };
}
/** every vertex through f(p, n) -> [p, n] (the normal renormalised) */
function xform(ps, f) {
  for (const p of ps)
    for (let i = 0; i < p.pos.length; i += 3) {
      const [q, n] = f([p.pos[i], p.pos[i + 1], p.pos[i + 2]], [p.nrm[i], p.nrm[i + 1], p.nrm[i + 2]]);
      const l = Math.hypot(n[0], n[1], n[2]) || 1;
      for (let c = 0; c < 3; c++) p.pos[i + c] = q[c], p.nrm[i + c] = n[c] / l;
    }
}
/** fit into a box: each axis scaled and moved so the bounds are lo..hi (an old prop's footprint and height) */
function fitBox(ps, lo, hi) {
  const b = bounds(ps), s = [0, 1, 2].map((c) => (hi[c] - lo[c]) / (b.hi[c] - b.lo[c]));
  xform(ps, (p, n) => [[0, 1, 2].map((c) => lo[c] + (p[c] - b.lo[c]) * s[c]), [n[0] / s[0], n[1] / s[1], n[2] / s[2]]]);
}
/** turn about x (a rock stood up on its end) */
function turnX(ps, a) {
  const c = Math.cos(a), s = Math.sin(a);
  xform(ps, (p, n) => [[p[0], p[1] * c - p[2] * s, p[1] * s + p[2] * c], [n[0], n[1] * c - n[2] * s, n[1] * s + n[2] * c]]);
}
/** uniform scale, then the base on y = 0 when `base` (the model's lowest point; trees keep their roots below) */
function scaleBase(ps, k, base) {
  const b = bounds(ps), dy = base ? -b.lo[1] * k : 0;
  xform(ps, (p, n) => [[p[0] * k, p[1] * k + dy, p[2] * k], n]);
}

// ── glb out ─────────────────────────────────────────────────────────────
class Out {
  constructor() { this.json = { asset: { version: '2.0', generator: 'emberthrone make-stylized' }, scene: 0, scenes: [{ nodes: [] }], nodes: [], meshes: [], materials: [], textures: [], images: [], samplers: [{ magFilter: 9729, minFilter: 9987, wrapS: 10497, wrapT: 10497 }], accessors: [], bufferViews: [], buffers: [{ byteLength: 0 }] }; this.chunks = []; this.len = 0; this.imgCache = new Map(); }
  view(buf, target) {
    const pad = (4 - (this.len % 4)) % 4;
    if (pad) this.chunks.push(Buffer.alloc(pad)), (this.len += pad);
    const v = { buffer: 0, byteOffset: this.len, byteLength: buf.length };
    if (target) v.target = target;
    this.chunks.push(buf), (this.len += buf.length);
    this.json.bufferViews.push(v);
    return this.json.bufferViews.length - 1;
  }
  acc(arr, type, ctype, target, minmax) {
    const n = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4 }[type];
    const buf = ctype === 5126 ? Buffer.from(new Float32Array(arr).buffer) : Buffer.from(new Uint32Array(arr).buffer);
    const a = { bufferView: this.view(buf, target), componentType: ctype, count: arr.length / n, type };
    if (minmax) {
      a.min = Array(n).fill(Infinity), a.max = Array(n).fill(-Infinity);
      for (let i = 0; i < arr.length; i++) a.min[i % n] = Math.min(a.min[i % n], arr[i]), a.max[i % n] = Math.max(a.max[i % n], arr[i]);
    }
    this.json.accessors.push(a);
    return this.json.accessors.length - 1;
  }
  tex(path, size, grade) {
    const key = path + JSON.stringify([size, grade]);
    if (!this.imgCache.has(key)) {
      this.json.images.push({ mimeType: 'image/png', bufferView: this.view(image(path, size, grade)) });
      this.json.textures.push({ sampler: 0, source: this.json.images.length - 1 });
      this.imgCache.set(key, this.json.textures.length - 1);
    }
    return this.imgCache.get(key);
  }
  /** a material from a source primitive's (its colour and normal images resized; roughness set; graded) */
  material(p, o = {}) {
    const m = { name: p.mat.name, pbrMetallicRoughness: { metallicFactor: 0, roughnessFactor: o.rough ?? 0.9 } };
    if (p.img) m.pbrMetallicRoughness.baseColorTexture = { index: this.tex(p.img, o.size ?? 1024, o.grade) };
    if (o.color) m.pbrMetallicRoughness.baseColorFactor = [...o.color, 1];
    if (p.nimg && o.normals !== false) m.normalTexture = { index: this.tex(p.nimg, o.nsize ?? 512) };
    if (o.emissive && m.pbrMetallicRoughness.baseColorTexture) m.emissiveFactor = o.emissive, m.emissiveTexture = { index: m.pbrMetallicRoughness.baseColorTexture.index };
    if (p.mat.alphaMode === 'MASK' && o.mask !== false) m.alphaMode = 'MASK', m.alphaCutoff = o.cutoff ?? p.mat.alphaCutoff ?? 0.5;
    if (p.mat.doubleSided && o.mask !== false) m.doubleSided = true;
    this.json.materials.push(m);
    return this.json.materials.length - 1;
  }
  /** a node with a mesh of the given primitives (each its own material options) */
  node(name, list, o = {}) {
    const primitives = list.map(({ p, mat }) => {
      const attributes = { POSITION: this.acc(p.pos, 'VEC3', 5126, 34962, true), NORMAL: this.acc(p.nrm, 'VEC3', 5126, 34962) };
      if (p.uv) attributes.TEXCOORD_0 = this.acc(p.uv, 'VEC2', 5126, 34962);
      if (p.col && o.colors !== false) {
        const c = [];
        for (let i = 0; i < p.col.length; i += p.colN) c.push(p.col[i], p.col[i + 1], p.col[i + 2], 1);
        attributes.COLOR_0 = this.acc(c, 'VEC4', 5126, 34962);
      }
      return { attributes, indices: this.acc(p.idx, 'SCALAR', 5125, 34963), material: mat };
    });
    this.json.meshes.push({ name, primitives });
    this.json.nodes.push({ name, mesh: this.json.meshes.length - 1 });
    this.json.scenes[0].nodes.push(this.json.nodes.length - 1);
  }
  write(path) {
    const pad = (4 - (this.len % 4)) % 4;
    if (pad) this.chunks.push(Buffer.alloc(pad)), (this.len += pad);
    this.json.buffers[0].byteLength = this.len;
    for (const k of ['textures', 'images', 'samplers']) if (!this.json[k].length) delete this.json[k];
    let js = Buffer.from(JSON.stringify(this.json));
    js = Buffer.concat([js, Buffer.alloc((4 - (js.length % 4)) % 4, 0x20)]);
    const bin = Buffer.concat(this.chunks);
    const head = Buffer.alloc(12), jh = Buffer.alloc(8), bh = Buffer.alloc(8);
    head.writeUInt32LE(0x46546c67, 0), head.writeUInt32LE(2, 4), head.writeUInt32LE(12 + 8 + js.length + 8 + bin.length, 8);
    jh.writeUInt32LE(js.length, 0), jh.writeUInt32LE(0x4e4f534a, 4);
    bh.writeUInt32LE(bin.length, 0), bh.writeUInt32LE(0x004e4942, 4);
    writeFileSync(path, Buffer.concat([head, jh, js, bh, bin]));
    console.log(`${path.split('/').pop()}: ${(this.len / 1024).toFixed(0)} KiB, ${this.json.meshes.reduce((s, m) => s + m.primitives.reduce((t, p) => t + this.json.accessors[p.indices].count / 3, 0), 0)} triangles`);
  }
}

// ── the models ──────────────────────────────────────────────────────────
// leaves: the kit's painted cards, graded per species toward the region's palette (one saturation for the world)
const LEAF = { size: 1024, cutoff: 0.35, rough: 0.85 };
const BARK = { size: 512, nsize: 512, rough: 0.95, mask: false }; // (the kit marks its bark alpha-tested and two-sided: solid here)
/** a tree: the bark primitive the Trunk, the leaves the Crown, scaled to `height` metres (the old species' size) */
function tree(name, src, height, leafGrade, barkGrade) {
  const ps = prims(src), b = bounds(ps);
  scaleBase(ps, height / b.hi[1], false);
  const o = new Out();
  const bark = ps.filter((p) => p.mat.alphaMode !== 'MASK' || /bark/i.test(p.mat.name)), leaves = ps.filter((p) => !bark.includes(p));
  o.node('Trunk', bark.map((p) => ({ p, mat: o.material(p, { ...BARK, grade: barkGrade }) })));
  o.node('Crown', leaves.map((p) => ({ p, mat: o.material(p, { ...LEAF, grade: leafGrade }) })), { colors: false });
  o.write(join(MOD, `flora_${name}.glb`));
}
/** a rock fitted into an old prop's box (lo..hi), optionally stood up first */
function rockFit(name, src, lo, hi, stand, dir = NATURE, opt = { size: 1024, rough: 0.92, grade: ROCK_GRADE }) {
  const ps = prims(src, dir);
  if (stand) turnX(ps, -Math.PI / 2);
  fitBox(ps, lo, hi);
  if (opt.flat) xform(ps, (p, n) => (p[1] < opt.flat ? [[p[0], 0, p[2]], n] : [p, n])); // a rounded bottom pressed flat on the floor, so it stands
  const o = new Out();
  o.node(name, ps.map((p) => ({ p, mat: o.material(p, opt) })));
  o.write(join(MOD, `${name}.glb`));
}
/** the village kit's building pieces (village.glb: wall, window, roof, gable), each its parts with their own materials
 * (brick, plaster, the beam's wood, the roof tiles), the normal maps the +Y set */
function village() {
  const o = new Out();
  for (const [name, src] of [['wall', 'Wall_UnevenBrick_Straight'], ['window', 'Wall_UnevenBrick_Window_Wide_Round'], ['roof', 'Roof_RoundTiles_6x8'], ['gable', 'Roof_Front_Brick6']]) {
    const ps = prims(src, VILLAGE);
    for (const p of ps) if (p.nimg) { const g = join(VN, p.nimg.split('/').pop()); if (existsSync(g)) p.nimg = g; }
    o.node(name, ps.map((p) => ({ p, mat: o.material(p, { size: 1024, nsize: 512, rough: 0.85 }) })));
  }
  o.write(join(MOD, 'village.glb'));
}
/** a held weapon from the props kit, as the game hangs its weapons on the hand: the grip at the origin, along +z to its
 * head, the head's broad side across y; `len` metres long from `bottom` (the haft's end below the fist) */
function weaponFit(name, src, len, bottom) {
  const ps = prims(src, PROPS), b = bounds(ps), ext = [0, 1, 2].map((c) => b.hi[c] - b.lo[c]);
  const ax = ext.indexOf(Math.max(...ext)), others = [0, 1, 2].filter((c) => c !== ax);
  // the head is the wider end (the lateral spread of the last fifth of the length at each end)
  const spread = (lo) => { let m = 0; for (const p of ps) for (let i = 0; i < p.pos.length; i += 3) { const t = (p.pos[i + ax] - b.lo[ax]) / ext[ax]; if (lo ? t < 0.2 : t > 0.8) for (const c of others) m = Math.max(m, Math.abs(p.pos[i + c] - (b.lo[c] + b.hi[c]) / 2)); } return m; };
  const dir = spread(false) >= spread(true) ? 1 : -1;
  const [broad, thin] = ext[others[0]] >= ext[others[1]] ? others : [others[1], others[0]];
  // the haft's line: the middle of the narrow end
  let n = 0, hb = 0, ht = 0;
  for (const p of ps) for (let i = 0; i < p.pos.length; i += 3) { const t = (p.pos[i + ax] - b.lo[ax]) / ext[ax]; if (dir > 0 ? t < 0.15 : t > 0.85) hb += p.pos[i + broad], ht += p.pos[i + thin], n++; }
  hb /= n, ht /= n;
  const k = len / ext[ax], end = dir > 0 ? b.lo[ax] : b.hi[ax];
  xform(ps, (p, nn) => [[(p[thin] - ht) * k, (p[broad] - hb) * k, bottom + (p[ax] - end) * dir * k], [nn[thin], nn[broad], nn[ax] * dir]]);
  // (a turn that mirrors flips the winding: keep it a rotation)
  const det = (() => { const M = [[0, 0, 0], [0, 0, 0], [0, 0, 0]]; M[0][thin] = 1, M[1][broad] = 1, M[2][ax] = dir; return M[0][0] * (M[1][1] * M[2][2] - M[1][2] * M[2][1]) - M[0][1] * (M[1][0] * M[2][2] - M[1][2] * M[2][0]) + M[0][2] * (M[1][0] * M[2][1] - M[1][1] * M[2][0]); })();
  if (det < 0) xform(ps, (p, nn) => [[-p[0], p[1], p[2]], [-nn[0], nn[1], nn[2]]]);
  const o = new Out();
  o.node(name, ps.map((p) => ({ p, mat: o.material(p, { size: 512, nsize: 256, rough: 0.6 }) })));
  o.write(join(MOD, `${name}.glb`));
  const c = bounds(ps); console.log(`${name}: ${c.lo.map((v) => v.toFixed(2))} .. ${c.hi.map((v) => v.toFixed(2))}`);
}
/** a model as it is, its base on the ground, scaled by k (foliage for the scatter, cliff pieces) */
function plain(name, src, k, opt = {}) {
  const ps = prims(src);
  scaleBase(ps, k, opt.base ?? true);
  if (opt.center) { const b = bounds(ps), cx = (b.lo[0] + b.hi[0]) / 2, cz = (b.lo[2] + b.hi[2]) / 2; xform(ps, (p, n) => [[p[0] - cx, p[1], p[2] - cz], n]); const c = bounds(ps); console.log(`${name}: half ${c.hi[0].toFixed(3)} x ${c.hi[2].toFixed(3)}, height ${c.hi[1].toFixed(3)}`); }
  const o = new Out();
  o.node(name, ps.map((p) => ({ p, mat: o.material(p, { size: opt.size ?? 512, rough: opt.rough ?? 0.9, grade: opt.grade?.[p.mat.name] ?? opt.grade?.all, cutoff: opt.cutoff }) })), { colors: opt.colors });
  o.write(join(MOD, `${name}.glb`));
}
/** the cliff pieces: six nodes in one glb, the three shapes in the grey and the desert stone */
function cliffs() {
  const o = new Out();
  for (const [set, img, grade] of [['cliff', null, CLIFF_GRADE], ['crag', 'Rocks_Desert_Diffuse.png', CRAG_GRADE]])
    for (const [k, src, sc] of [['a', 'Rock_Medium_1', 1 / 2.26], ['b', 'Rock_Medium_2', 1 / 1.9], ['c', 'Rock_Medium_3', 1 / 2.32]]) {
      const ps = prims(src);
      scaleBase(ps, sc, true);
      const b = bounds(ps), cx = (b.lo[0] + b.hi[0]) / 2, cz = (b.lo[2] + b.hi[2]) / 2;
      xform(ps, (p, n) => [[p[0] - cx, p[1], p[2] - cz], n]);
      if (img) for (const p of ps) p.img = join(NATURE, img);
      o.node(`${set}_${k}`, ps.map((p) => ({ p, mat: o.material(p, { size: 1024, rough: 0.92, grade }) })));
    }
  o.write(join(MOD, 'cliffs.glb'));
}
// the desert stone a little darker and less saturated than the kit's: a warm sandstone for the canyon and the keep
const CRAG_GRADE = { modulate: [84, 52, 100] };
// the rocks' painted atlas a touch cooler and less green than the kit's, so stone reads as stone next to the grass
const ROCK_GRADE = { modulate: [122, 70, 98] };
// the cliffs a little darker and warmer than the boulders: big faces of a sandy grey stone under the grass
const CLIFF_GRADE = { modulate: [82, 75, 96] };
const PROP_MAT = { size: 1024, nsize: 512, rough: 0.8 };
// Three fans of folded marsh leaves and a seed spike. Keep them in
// one wind-driven mesh. Vertex colours are linear, darkest at the roots.
function reeds() {
  const o = new Out()
  const p = { pos: [], nrm: [], uv: [], col: [], colN: 3, idx: [], mat: { name: 'Sedge', doubleSided: true } }
  function vertex(x, y, z, nx, ny, nz, rgb, light) {
    const l = Math.hypot(nx, ny, nz)
    p.pos.push(x, y, z)
    p.nrm.push(nx/l, ny/l, nz/l)
    p.col.push(...rgb.map(v => v*light))
  }
  for (const [x, z, scale, phase] of [[0, 0, 1, 0], [.26, -.12, .74, 2], [-.22, .18, .84, 4]]) {
    for (let i = 0; i < 9; i++) {
      const a = phase + i*2.4, c = Math.cos(a), s = Math.sin(a)
      const reach = (.14 + i*.047)*scale, h = (1.24 - i*.072 + .08*Math.sin(5*a))*scale
      const green = i%4 === 0 ? [.21, .24, .056] : i%3 === 0 ? [.048, .19, .108] : [.083, .24, .095]
      for (const t of [0, .46, .79, 1]) {
        const r = .066 + reach*t*t, y = h*(t + .28*t*(1-t))
        const w = scale*(t === 1 ? .002 : t > .7 ? .021 : .036)
        const k = p.pos.length/3
        for (const side of [-1, 1]) {
          p.uv.push(.5+side*.48, .02+.96*t)
          vertex(x+c*r-s*w*side, y, z+s*r+c*w*side, -c-side*.44*s, .26+t*reach*2, -s+side*.44*c,
                 green, (.12 + .76*t)*(1+side*.17))
        }
        if (t) p.idx.push(k-2,k-1,k, k,k-1,k+1)
      }
    }
  }
  {
    const x = .02, z = -.02, bend = .094, h = 1.48
    for (const [t,r,tone] of [[0,.013,.16],[.81,.01,.78],[.83,.031,.64],[.97,.029,1],[1,.005,1.6]]) {
      const k = p.pos.length/3
      for (let j = 0; j < 5; j++) {
        const c = Math.cos(j*Math.PI*.4), s = Math.sin(j*Math.PI*.4)
        p.uv.push(.03+j*.23, .02+.96*t)
        vertex(x+bend*t*t+c*r, h*t, z+s*r, c, t === 1 ? 1 : .13, s,
               t <= .81 ? [.24,.28,.062] : [.27,.075,.017], tone)
        const u = k+j, v = k+(j+1)%5
        if (t) p.idx.push(u-5,u,v-5, v-5,u,v)
      }
    }
  }
  // Long fibres and a pale central vein across the curved blades.
  const tex = join(TMP, 'sedge.ppm')
  const rgb = Buffer.alloc(64*128*3)
  for (let y = 0; y < 128; y++) for (let x = 0; x < 64; x++) {
    const d = Math.abs(x-31.5 + Math.sin(y*.056))
    const vein = d < 1.5 || d > 29 ? 34 : 0
    const fibre = 13*Math.cos(x*1.9+y*.012) + 11*Math.sin(x*.54-y*.025)
    const v = 194 + fibre + vein
    rgb.set([v, v+5, v-9], (y*64+x)*3)
  }
  writeFileSync(tex, Buffer.concat([Buffer.from('P6\n64 128\n255\n'), rgb]))
  p.img = tex
  o.node('reeds', [{ p, mat: o.material(p) }])
  rmSync(tex)
  o.write(join(MOD, 'reeds.glb'))
}

const MODELS = {
  // the meadow's oaks and birches (the old species' heights: 7 and 7.7 m)
  flora_oak: () => tree('oak', 'CommonTree_1', 7.0, { modulate: [104, 95, 100] }),
  flora_birch: () => tree('birch', 'CommonTree_3', 7.8, { modulate: [112, 92, 96] }),
  // the other regions' species, each the kit's tree graded to its region's palette (the old species' heights)
  flora_pine: () => tree('pine', 'Pine_1', 7.0, { modulate: [96, 90, 100] }),
  flora_fir: () => tree('fir', 'Pine_3', 6.6, { modulate: [112, 55, 112] }), // frosted blue-green
  flora_aspen: () => tree('aspen', 'CommonTree_5', 6.2, { modulate: [125, 130, 84] }), // the canyon's gold
  flora_willow: () => tree('willow', 'CommonTree_2', 6.4, { modulate: [100, 95, 118] }), // the marsh's teal
  flora_windswept: () => tree('windswept', 'CommonTree_4', 6.0, { modulate: [108, 92, 98] }),
  flora_deepwood: () => tree('deepwood', 'CommonTree_1', 9.0, { modulate: [78, 90, 122] }), // the wood's deep teal, a tall oak
  // the boulders in the old props' boxes (rock.glb: -0.74..0.74, 0..1.16, -1.05..1.05; rock_tall stood up: -0.86..0.86, 0..2.6, -1.1..1.1)
  rock: () => rockFit('rock', 'Rock_Medium_2', [-0.74, 0, -1.05], [0.74, 1.16, 1.05], false),
  rock_tall: () => rockFit('rock_tall', 'Rock_Medium_3', [-0.86, 0, -1.1], [0.86, 2.6, 1.1], true),
  // the cliff pieces (cliffs.glb): the kit's three rocks at their own shape, a metre unit, in its grey stone (cliff_a..c)
  // and its desert stone (crag_a..c), one texture each set (world.c leans, scales, tints and heaps them over the faces)
  cliffs: () => cliffs(),
  // the villages' props (the Fantasy Props and Medieval Village kits) in the old props' boxes, so the bodies world.c
  // gives them (dress: HR, HH) and the grounding hold: barrels, crates, sacks, the cart
  // the raiders' weapon: the kit's bronze axe in place of the old flat cleaver, the cleaver's length (the game's name stays)
  // the Pebbles scatter's stone: the kit's round pebble in its painted path-rock grey-brown, darker than the sand and the
  // paths it lies on (the old pale one read as a hole in the sand), in the old pebble's box (the scatter scales it)
  pebble: () => rockFit('pebble', 'Pebble_Round_2', [-0.77, -0.25, -0.59], [0.85, 0.55, 0.62], false, NATURE, { size: 256, rough: 0.9, grade: { modulate: [72, 70, 100] } }),
  reeds,
  village: () => village(),
  flora_glowcap: () => execFileSync(process.execPath, [join(HERE, 'make-glowcap.mjs')], { stdio: 'inherit' }),
  cleaver: () => weaponFit('cleaver', 'Axe_Bronze', 0.82, -0.14),
  barrel: () => rockFit('barrel', 'Barrel', [-0.36, 0, -0.36], [0.36, 0.83, 0.36], false, PROPS, PROP_MAT),
  crate: () => rockFit('crate', 'Crate_Wooden', [-0.4, 0, -0.37], [0.4, 0.61, 0.37], false, PROPS, PROP_MAT),
  sacks: () => rockFit('sacks', 'Bag', [-0.47, 0, -0.32], [0.47, 0.57, 0.32], false, PROPS, { ...PROP_MAT, flat: 0.08 }),
  cart: () => rockFit('cart', 'Prop_Wagon', [-0.79, 0, -2.4], [0.79, 1.23, 1.0], false, VILLAGE, PROP_MAT),
  // the foliage the terrain scatters: about a metre each (the layers scale them)
  bush: () => plain('bush', 'Bush_Common', 1, { size: 512, rough: 0.85, cutoff: 0.35, base: false, grade: { all: { modulate: [80, 85, 160] } } }), // (its leaf sheet is the kit's autumn red: turned green)
  bush_flowers: () => plain('bush_flowers', 'Bush_Common_Flowers', 1, { size: 512, rough: 0.85, cutoff: 0.35, base: false }),
  fern: () => plain('fern', 'Fern_1', 0.16, { size: 512, rough: 0.85, cutoff: 0.35, base: false }),
  flowers_a: () => plain('flowers_a', 'Flower_3_Group', 0.5, { size: 512, rough: 0.85, cutoff: 0.35, base: false }),
  flowers_b: () => plain('flowers_b', 'Flower_4_Group', 0.42, { size: 512, rough: 0.85, cutoff: 0.35, base: false }),
  grass_tall: () => plain('grass_tall', 'Grass_Common_Tall', 0.5, { size: 256, rough: 0.9, cutoff: 0.35, base: false }),
  grass_wispy: () => plain('grass_wispy', 'Grass_Wispy_Tall', 0.5, { size: 256, rough: 0.9, cutoff: 0.35, base: false }),
  plant: () => plain('plant', 'Plant_1_Big', 0.35, { size: 512, rough: 0.85, cutoff: 0.35, base: false }),
};

// ── the buildings' materials: the village kit's painted tiling sets as world.c's <set>_c / _n / _orm ─────────
const VN = join(VILLAGE_TEX, 'Normals Godot-Unity'); // (+Y normals, as glTF and three.c read them)
/** colour (graded), normal and an ORM (occlusion 1, the roughness map in green, metalness 0), 1024 square; crop: a band
 * of a trim sheet [y0, y1] (fractions of its height) stacked to a square */
function set(name, base, normal, rough, o = {}) {
  const N = 1024, tmp = (k) => join(TMP, `${name}-${k}.png`);
  const prep = (src, out, extra = []) => {
    const a = [src, '-resize', `${N}x${N}!`];
    if (o.crop) {
      const [y0, y1] = o.crop, h = Math.round((y1 - y0) * N), rep = Math.max(1, Math.round(N / h / (o.squash ?? 1)));
      a.push('-crop', `${N}x${h}+0+${Math.round(y0 * N)}`, '+repage', '(', '+clone', ')');
      for (let i = 2; i < rep; i++) a.push('(', '-clone', '0', ')');
      a.push('-append', '-resize', `${N}x${N}!`);
    }
    magick(...a, ...extra, '-strip', out);
  };
  const grade = [];
  if (o.modulate) grade.push('-modulate', o.modulate.join(','));
  if (o.mul) grade.push('-channel', 'R', '-evaluate', 'multiply', String(o.mul[0]), '-channel', 'G', '-evaluate', 'multiply', String(o.mul[1]), '-channel', 'B', '-evaluate', 'multiply', String(o.mul[2]), '+channel');
  prep(base, join(TEX, `${name}_c.png`), grade);
  prep(normal, join(TEX, `${name}_n.png`));
  if (rough) {
    prep(rough, tmp('r'), ['-colorspace', 'gray']);
    magick('(', '-size', `${N}x${N}`, 'xc:white', ')', '(', tmp('r'), ...(o.roughAdd ? ['-evaluate', 'add', String(o.roughAdd * 100) + '%'] : []), ')', '(', '-size', `${N}x${N}`, 'xc:black', ')', '-set', 'colorspace', 'sRGB', '-combine', '-depth', '8', '-define', 'png:color-type=2', join(TEX, `${name}_orm.png`));
    rmSync(tmp('r'));
  } else magick('-size', `${N}x${N}`, `xc:rgb(255,${Math.round((o.rough ?? 0.85) * 255)},0)`, '-depth', '8', '-define', 'png:color-type=2', join(TEX, `${name}_orm.png`));
  console.log(`${name}_c/_n/_orm`);
}
const T = (f) => join(VILLAGE_TEX, f);
const SETS = {
  // the hollow's ruins, the stairs: rounded fieldstones in a warm mortar
  stone: () => set('stone', T('T_UnevenBrick_BaseColor.png'), join(VN, 'T_UnevenBrick_Normal.png'), T('T_UnevenBrick_Roughness.png'), { modulate: [104, 90, 100] }),
  // the keep: coursed brick in a dusky red
  stone_red: () => set('stone_red', T('T_RedBrick_BaseColor.png'), join(VN, 'T_Brick_Normal.png'), T('T_Brick_Roughness.png'), { modulate: [82, 72, 96] }),
  // the temple: pale coursed ashlar
  marble: () => set('marble', T('T_Brick_BaseColor.png'), join(VN, 'T_Brick_Normal.png'), T('T_Brick_Roughness.png'), { modulate: [128, 70, 100] }),
  // flagstones and copings: the trim sheet's long grey slabs
  flag: () => set('flag', T('T_RockTrim_BaseColor.png'), join(VN, 'T_RockTrim_Normal.png'), null, { crop: [0.33, 0.585], rough: 0.8 }),
  // planks: the trim sheet's dark boards
  wood: () => set('wood', T('T_WoodTrim_BaseColor.png'), join(VN, 'T_WoodTrim_Normal.png'), null, { crop: [0.318, 0.612], rough: 0.85, modulate: [108, 100, 100] }),
  // roofs: round clay tiles
  slate: () => set('slate', T('T_RoundTiles_BaseColor.png'), join(VN, 'T_RoundTiles_Normal.png'), T('T_RoundTiles_Roughness.png'), { modulate: [96, 90, 100] }),
};

for (const [k, f] of [...Object.entries(MODELS), ...Object.entries(SETS)]) if (!only.length || only.includes(k)) f();
