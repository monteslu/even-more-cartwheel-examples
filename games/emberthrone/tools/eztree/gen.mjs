// Headless ez-tree -> game-ready GLB (bark + alpha-tested foliage cards).
// usage: node gen.mjs <config.json> [<config.json> ...]
// Writes ../../candidates/<name>/{<name>.glb, src/, LICENSE.txt, stats.txt}
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import sharp from 'sharp';
import { buildCard } from './cards.mjs';

// ez-tree's bundled TextureLoader calls document.createElementNS for its (unused here) built-in textures.
globalThis.document = { createElementNS: () => ({ addEventListener() {}, removeEventListener() {}, style: {}, setAttribute() {} }) };
const THREE = await import('three');
const { Tree } = await import('@dgreenheck/ez-tree');

const HERE = path.dirname(fileURLToPath(import.meta.url));
const CANDS = path.resolve(HERE, '../../../../out/eztree');
const EZ_VERSION = JSON.parse(fs.readFileSync(path.join(HERE, 'node_modules/@dgreenheck/ez-tree/package.json'))).version;
const THREE_VERSION = JSON.parse(fs.readFileSync(path.join(HERE, 'node_modules/three/package.json'))).version;

function deepMerge(dst, src) {
  for (const [k, v] of Object.entries(src)) {
    if (v && typeof v === 'object' && !Array.isArray(v) && dst[k] && typeof dst[k] === 'object') deepMerge(dst[k], v);
    else dst[k] = v;
  }
  return dst;
}

/** Generate the tree and return raw arrays plus per-branch ring layout for UV rebuild. */
function growTree(cfg) {
  const tree = new Tree();
  if (cfg.preset) tree.loadPreset(cfg.preset);
  deepMerge(tree.options, cfg.options ?? {});
  const layout = [];
  const orig = tree.generateBranch.bind(tree);
  tree.generateBranch = (branch) => {
    layout.push({ start: tree.branches.verts.length / 3, sections: branch.sectionCount, segs: branch.segmentCount, level: branch.level });
    return orig(branch);
  };
  layout.length = 0;
  tree.generate();
  return { tree, layout };
}

function buildArrays(cfg, tree, layout) {
  const b = tree.branches;
  // no card configured = leafless tree: drop the terminal leaf quads ez-tree always adds to deciduous tips
  const l = cfg.card ? tree.leaves : { verts: [], normals: [], uvs: [], indices: [] };
  // scale to target height (ez-tree units are arbitrary)
  let ymax = 0, ymin = Infinity;
  for (let i = 1; i < b.verts.length; i += 3) { ymax = Math.max(ymax, b.verts[i]); ymin = Math.min(ymin, b.verts[i]); }
  for (let i = 1; i < l.verts.length; i += 3) ymax = Math.max(ymax, l.verts[i]);
  const s = cfg.height / (ymax - Math.min(0, ymin));
  const bp = Float32Array.from(b.verts, v => v * s);
  const bn = Float32Array.from(b.normals);
  const buv = new Float32Array(bp.length / 3 * 2);
  const tile = cfg.bark.tileMeters ?? 1.0; // world metres covered by one bark texture repeat
  for (const br of layout) {
    const ring = br.segs + 1;
    let vacc = 0;
    for (let i = 0; i <= br.sections; i++) {
      const r0 = br.start + i * ring;
      // ring radius from first vertex to ring centre
      let cx = 0, cy = 0, cz = 0;
      for (let j = 0; j < br.segs; j++) { cx += bp[(r0 + j) * 3]; cy += bp[(r0 + j) * 3 + 1]; cz += bp[(r0 + j) * 3 + 2]; }
      cx /= br.segs; cy /= br.segs; cz /= br.segs;
      if (i > 0) {
        const p0 = br.start + (i - 1) * ring;
        let px = 0, py = 0, pz = 0;
        for (let j = 0; j < br.segs; j++) { px += bp[(p0 + j) * 3]; py += bp[(p0 + j) * 3 + 1]; pz += bp[(p0 + j) * 3 + 2]; }
        px /= br.segs; py /= br.segs; pz /= br.segs;
        vacc += Math.hypot(cx - px, cy - py, cz - pz);
      }
      if (i === 0) {
        const rad = Math.hypot(bp[r0 * 3] - cx, bp[r0 * 3 + 1] - cy, bp[r0 * 3 + 2] - cz);
        br.urep = Math.max(1, Math.round(2 * Math.PI * rad / tile));
      }
      for (let j = 0; j <= br.segs; j++) {
        buv[(r0 + j) * 2] = (j / br.segs) * br.urep;
        buv[(r0 + j) * 2 + 1] = -(vacc / tile); // glTF v runs down the image; repeat wrap makes sign irrelevant
      }
    }
  }
  const bi = Uint32Array.from(b.indices);

  const lp = Float32Array.from(l.verts, v => v * s);
  const nl = lp.length / 3;
  const luv = new Float32Array(nl * 2);
  for (let i = 0; i < nl; i++) { luv[i * 2] = l.uvs[i * 2]; luv[i * 2 + 1] = 1 - l.uvs[i * 2 + 1]; }
  const li = Uint32Array.from(l.indices);
  // foliage normals: per-quad face normal blended toward "away from crown centre" (classic SpeedTree-era trick for soft canopy lighting)
  const ln = new Float32Array(nl * 3);
  let ccx = 0, ccy = 0, ccz = 0;
  for (let i = 0; i < nl; i++) { ccx += lp[i * 3]; ccy += lp[i * 3 + 1]; ccz += lp[i * 3 + 2]; }
  ccx /= nl || 1; ccy /= nl || 1; ccz /= nl || 1;
  ccy -= cfg.height * (cfg.leafNormalCentreDrop ?? 0.1);
  const blend = cfg.leafNormalBlend ?? 0.6;
  for (let q = 0; q < nl / 4; q++) {
    const v = (k) => [lp[(q * 4 + k) * 3], lp[(q * 4 + k) * 3 + 1], lp[(q * 4 + k) * 3 + 2]];
    const [a, b2, c] = [v(0), v(1), v(2)];
    const e1 = [b2[0] - a[0], b2[1] - a[1], b2[2] - a[2]], e2 = [c[0] - a[0], c[1] - a[1], c[2] - a[2]];
    let fn = [e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]];
    const fl = Math.hypot(...fn) || 1; fn = fn.map(x => x / fl);
    for (let k = 0; k < 4; k++) {
      const p = v(k); let d = [p[0] - ccx, p[1] - ccy, p[2] - ccz]; const dl = Math.hypot(...d) || 1; d = d.map(x => x / dl);
      // face normal sign is arbitrary for a double-sided card: orient it outward first
      const sgn = fn[0] * d[0] + fn[1] * d[1] + fn[2] * d[2] < 0 ? -1 : 1;
      let n = [0, 1, 2].map(j => fn[j] * sgn * (1 - blend) + d[j] * blend); const nl2 = Math.hypot(...n) || 1;
      for (let j = 0; j < 3; j++) ln[(q * 4 + k) * 3 + j] = n[j] / nl2;
    }
  }
  return { bark: { pos: bp, nrm: bn, uv: buv, idx: bi }, leaves: { pos: lp, nrm: ln, uv: luv, idx: li }, scale: s };
}

function writeGlb(outPath, name, prims, images) {
  const chunks = []; let off = 0; const bufferViews = [], accessors = [];
  const pushBuf = (buf, target) => {
    const pad = (4 - (off % 4)) % 4; if (pad) { chunks.push(Buffer.alloc(pad)); off += pad; }
    bufferViews.push({ buffer: 0, byteOffset: off, byteLength: buf.length, ...(target ? { target } : {}) });
    chunks.push(buf); off += buf.length; return bufferViews.length - 1;
  };
  const acc = (arr, type, comps, target, minmax) => {
    const bv = pushBuf(Buffer.from(arr.buffer, arr.byteOffset, arr.byteLength), target);
    const a = { bufferView: bv, componentType: arr instanceof Float32Array ? 5126 : arr instanceof Uint16Array ? 5123 : 5125, count: arr.length / comps, type };
    if (minmax) {
      const mn = Array(comps).fill(Infinity), mx = Array(comps).fill(-Infinity);
      for (let i = 0; i < arr.length; i++) { mn[i % comps] = Math.min(mn[i % comps], arr[i]); mx[i % comps] = Math.max(mx[i % comps], arr[i]); }
      a.min = mn; a.max = mx;
    }
    accessors.push(a); return accessors.length - 1;
  };
  const gltfImages = [], textures = [], materials = [], primitives = [];
  for (const im of images) {
    const bv = pushBuf(im.data);
    gltfImages.push({ name: im.name, bufferView: bv, mimeType: im.mime });
    textures.push({ sampler: 0, source: gltfImages.length - 1, name: im.name });
  }
  for (const p of prims) {
    if (!p.idx.length) continue;
    materials.push(p.material);
    const nv = p.pos.length / 3;
    const idx = nv < 65536 ? Uint16Array.from(p.idx) : p.idx;
    primitives.push({
      attributes: { POSITION: acc(p.pos, 'VEC3', 3, 34962, true), NORMAL: acc(p.nrm, 'VEC3', 3, 34962), TEXCOORD_0: acc(p.uv, 'VEC2', 2, 34962) },
      indices: acc(idx, 'SCALAR', 1, 34963), material: materials.length - 1, mode: 4,
    });
  }
  const bin = Buffer.concat(chunks); const binPad = Buffer.concat([bin, Buffer.alloc((4 - (bin.length % 4)) % 4)]);
  const json = {
    asset: { version: '2.0', generator: `ez-tree ${EZ_VERSION} + three ${THREE_VERSION} via oax trees/tools/eztree/gen.mjs` },
    scene: 0, scenes: [{ nodes: [0] }], nodes: [{ name, mesh: 0 }], meshes: [{ name, primitives }],
    materials, textures, images: gltfImages,
    samplers: [{ magFilter: 9729, minFilter: 9987, wrapS: 10497, wrapT: 10497 }],
    accessors, bufferViews, buffers: [{ byteLength: binPad.length }],
  };
  let js = Buffer.from(JSON.stringify(json)); js = Buffer.concat([js, Buffer.alloc((4 - (js.length % 4)) % 4, 0x20)]);
  const header = Buffer.alloc(12); header.writeUInt32LE(0x46546c67, 0); header.writeUInt32LE(2, 4); header.writeUInt32LE(12 + 8 + js.length + 8 + binPad.length, 8);
  const ch = (len, type) => { const b = Buffer.alloc(8); b.writeUInt32LE(len, 0); b.writeUInt32LE(type, 4); return b; };
  fs.writeFileSync(outPath, Buffer.concat([header, ch(js.length, 0x4e4f534a), js, ch(binPad.length, 0x004e4942), binPad]));
}

// Paper birch has transverse lenticels and dark scars where the papery
// surface has peeled. Wrap both axes so marks continue over the UV seam.
function birchMarks(data, size, seed) {
  const rand = () => ((seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0) / 4294967296);
  for (let i = 0; i < 192; i++) {
    const scar = i < 17, x = Math.floor(rand()*size), y = Math.floor(rand()*size);
    const w = size * (scar ? .04 + rand()*.095 : .006 + rand()**2*.052);
    const h = size * (scar ? .005 + rand()*.015 : .0009 + rand()*.0024);
    const lean = rand()*.18 - .09, depth = .35 + rand()*.52;
    let drift = 0;
    for (let u = -Math.floor(w); u <= w; u++) {
      drift = drift*.92 + (rand()-.5)*h*.23;
      const cy = y + Math.round(lean*u + drift + (scar ? h*.6*Math.cos(3*u/w) : 0));
      const r = h * (1 - (u/w)**2) * (.74 + rand()*.48);
      for (let v = -Math.ceil(r); v <= Math.ceil(r); v++) {
        const a = depth * Math.min(1, r+1-Math.abs(v)) * (.82+.18*rand());
        const p = 3 * (((cy+v+size)%size)*size + (x+u+size)%size);
        for (let c=0; c<3; c++) data[p+c] *= 1-a;
      }
    }
  }
}

async function gradeBark(srcPath, g, outPath, size) {
  const { data, info } = await sharp(srcPath).removeAlpha().resize(size, size).raw().toBuffer({ resolveWithObject: true });
  const t = g.tint ?? [1, 1, 1], sat = g.sat ?? 1, gain = g.gain ?? 1;
  for (let i = 0; i < data.length; i += 3) {
    const r = data[i] / 255, gg = data[i + 1] / 255, b = data[i + 2] / 255, lum = 0.2126 * r + 0.7152 * gg + 0.0722 * b;
    const c = [r, gg, b].map((v, k) => Math.min(1, Math.max(0, (lum + (v - lum) * sat) * t[k] * gain)));
    data[i] = c[0] * 255; data[i + 1] = c[1] * 255; data[i + 2] = c[2] * 255;
  }
  if (g.lenticels) birchMarks(data, size, g.lenticels);
  await sharp(data, { raw: info }).jpeg({ quality: 88, mozjpeg: true }).toFile(outPath);
}

async function run(cfgPath) {
  const cfg = JSON.parse(fs.readFileSync(cfgPath));
  const cfgDir = path.dirname(path.resolve(cfgPath));
  const dir = path.join(CANDS, cfg.name), src = path.join(dir, 'src'), tex = path.join(src, 'textures');
  fs.mkdirSync(tex, { recursive: true });
  const { tree, layout } = growTree(cfg);
  const g = buildArrays(cfg, tree, layout);

  const barkOut = path.join(tex, `${cfg.name}_bark.jpg`);
  await gradeBark(path.resolve(cfgDir, cfg.bark.texture), cfg.bark.grade ?? {}, barkOut, cfg.bark.size ?? 1024);
  const images = [{ name: 'bark', mime: 'image/jpeg', data: fs.readFileSync(barkOut) }];
  const prims = [{ ...g.bark, material: { name: 'bark', pbrMetallicRoughness: { baseColorTexture: { index: 0 }, metallicFactor: 0, roughnessFactor: 1 } } }];
  let card = null;
  if (cfg.card && g.leaves.idx.length) {
    const cardOut = path.join(tex, `${cfg.name}_leaves.png`);
    card = await buildCard(cfg.card, cfgDir, cardOut);
    images.push({ name: 'leaves', mime: 'image/png', data: fs.readFileSync(cardOut) });
    prims.push({ ...g.leaves, material: { name: 'leaves', pbrMetallicRoughness: { baseColorTexture: { index: 1 }, metallicFactor: 0, roughnessFactor: 1 }, alphaMode: 'MASK', alphaCutoff: 0.5, doubleSided: true } });
  }
  const glb = path.join(dir, `${cfg.name}.glb`);
  writeGlb(glb, cfg.name, prims, images);

  // provenance copies
  fs.copyFileSync(path.resolve(cfgPath), path.join(src, `${cfg.name}.json`));
  for (const f of ['gen.mjs', 'cards.mjs', 'package.json', 'package-lock.json']) fs.copyFileSync(path.join(HERE, f), path.join(src, f));
  const usedSrc = new Set([cfg.bark.texture, ...Object.values(cfg.card?.sources ?? {}).flatMap(s => [s.diff, s.alpha].filter(Boolean))]);
  const srcDir = path.join(tex, 'sources'); fs.mkdirSync(srcDir, { recursive: true });
  for (const f of usedSrc) fs.copyFileSync(path.resolve(cfgDir, f), path.join(srcDir, path.basename(f)));
  fs.writeFileSync(path.join(src, 'resolved_options.json'), JSON.stringify(tree.options, null, 1));

  const barkTris = g.bark.idx.length / 3, leafTris = g.leaves.idx.length / 3, cards = leafTris / 2;
  const bmeta = await sharp(barkOut).metadata();
  const stats = [
    `name: ${cfg.name}`, `species intent: ${cfg.species}`,
    `generator: ez-tree ${EZ_VERSION} (MIT) on three ${THREE_VERSION}, headless node`,
    `height: ${cfg.height} m (glTF Y-up, metres, base at origin)`,
    `tris total: ${barkTris + leafTris}  (bark ${barkTris}, foliage ${leafTris})`,
    `alpha cards: ${cards} quads (${cfg.options?.leaves?.billboard ?? 'preset'} billboard), alphaMode MASK cutoff 0.5, doubleSided`,
    `verts: bark ${g.bark.pos.length / 3}, foliage ${g.leaves.pos.length / 3}`,
    `textures: bark ${path.basename(barkOut)} ${bmeta.width}x${bmeta.height} JPEG ${fs.statSync(barkOut).size} B` + (card ? `; leaves ${cfg.name}_leaves.png ${card.size}x${card.size} RGBA PNG ${fs.statSync(path.join(tex, `${cfg.name}_leaves.png`)).size} B, alpha coverage ${(card.coverage * 100).toFixed(1)}%` : '; no foliage'),
    `materials: bark (opaque), ${card ? 'leaves (MASK 0.5, double-sided)' : ''}`,
    `glb: ${fs.statSync(glb).size} B`,
    `regen: cd trees/tools/eztree && node gen.mjs configs/${path.basename(cfgPath)}`,
  ].join('\n') + '\n';
  fs.writeFileSync(path.join(dir, 'stats.txt'), stats);
  fs.writeFileSync(path.join(dir, 'LICENSE.txt'), licenseText(cfg));
  console.log(stats);
}

function licenseText(cfg) {
  const lines = [
    `${cfg.name}: procedurally generated tree (${cfg.species})`,
    `Generated 2026-10-04 with trees/tools/eztree/gen.mjs.`,
    '',
    'GEOMETRY / GENERATOR',
    `  Generator: EZ-Tree ${EZ_VERSION} by Daniel Greenheck, MIT License (Copyright (c) 2024 Daniel Greenheck)`,
    '    https://github.com/dgreenheck/ez-tree  https://www.npmjs.com/package/@dgreenheck/ez-tree',
    '    The generated mesh is program output; MIT places no restriction on it. The EZ-Tree MIT notice is',
    '    reproduced below anyway. src/gen.mjs and src/cards.mjs are the oax wrapper scripts (same terms as the oax repo).',
    '  three.js (MIT) used as the math/geometry library: https://github.com/mrdoob/three.js',
    '  EZ-Tree\'s OWN bundled bark/leaf textures are NOT used (leaf textures have unclear provenance,',
    '    see https://github.com/dgreenheck/ez-tree/issues/30).',
    '',
    'TEXTURES (all CC0 1.0 public domain, https://creativecommons.org/publicdomain/zero/1.0/)',
    ...cfg.credits.map(c => '  ' + c),
    '  The leaves PNG is a new composite built by cards.mjs from the CC0 sprites above (cut out, rotated,',
    '  colour graded); the bark JPG is a colour-graded resize of the CC0 bark above.',
    '',
    'ATTRIBUTION LINE (courtesy, not legally required):',
    `  "${cfg.name}" tree generated with EZ-Tree by Daniel Greenheck (MIT); textures CC0 from ${[...new Set(cfg.credits.map(c => c.includes('polyhaven') ? 'Poly Haven' : 'ambientCG'))].join(' and ')}.`,
    '',
    'EZ-Tree MIT License text:',
    fs.readFileSync(path.join(HERE, 'node_modules/@dgreenheck/ez-tree/LICENSE'), 'utf8'),
  ];
  return lines.join('\n');
}

for (const c of process.argv.slice(2)) await run(c);
