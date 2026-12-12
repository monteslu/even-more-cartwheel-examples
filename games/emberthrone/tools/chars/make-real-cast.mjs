// make-real-cast.mjs: the realistic cast's glbs from what tools/chars/blender/real_cast.py dumped (out/real/<name>.json
// and .bin, out/textures/<name>_*.png). Each figure on its full skeleton (MPFB's game-engine rig under the game's
// bone names: Hips, Spine, Spine2, Chest, Neck, Head, the shoulders, arms, hands and every finger joint, the legs, feet
// and toes, and the chains of its hair and its skirts), joints with no rest rotation (the retargeting turns each bone
// from its rest), no clips: its .cwimport retargets the motion (assets/anim/ual.glb) when the cart is packed.
// Three skinned meshes on one skin: Body; Face (the triangles the face targets move, one ring round them, with the
// ARKit-named targets cw_face finds: a morphed mesh is drawn on its own and reads every target per vertex, so only the
// face carries them); Hair (alpha-tested cards, which cast no shadow: view.c shadows()).
//   node tools/chars/make-real-cast.mjs [name ...]
import { readFileSync, writeFileSync, existsSync, copyFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { Glb } from './gltf-writer.mjs';
import { addRobeFront } from './robe-front.mjs';

const HERE = dirname(fileURLToPath(import.meta.url));
const OUT = process.env.ADV_MODELS_OUT || join(HERE, '..', '..', 'assets', 'models');
const RDIR = join(HERE, 'out', 'real');
const TEX = join(HERE, 'out', 'textures');
const CWIMPORT = readFileSync(join(HERE, 'cwimport.txt'), 'utf8');
const lerp = (a, b, t) => a + (b - a) * t;
const sub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]];

// each figure carries the clips its kind plays (as tools/chars/make-characters.mjs)
const LOCO = ['idle', 'idle_w', 'walk_w', 'run_w', 'walk_back', 'strafe_l', 'strafe_r', 'rest', 'lying', 'roll', 'backstep', 'hit', 'hit_hard', 'knockdown', 'getup'];
const HERO = 'slash1 slash2 slash3 heavy swing slam kneel rise drink pickup push';
const FOE = 'slash1 swing slam stab bash roar';
const clipsOf = (name) => [...LOCO, ...({ wayfarer: HERO, warden: HERO, guide: FOE, raider: FOE, brute: FOE, lancer: FOE }[name] ?? 'slash1 swing slam stab haymaker heavy lariat roar').split(' ')];

// The file carries the shading (glTF material extensions): cloth matte with a soft grazing sheen and little specular;
// leather a thin clear coat; metal its own metal and roughness maps; skin moderate roughness with the engine's skin
// shading (extras.skin_shading); eyes a wet coat; hair a sheen, alpha tested and two-sided.
function shading(cls, dark) {
  const ext = {};
  if (cls === 'outfit' || cls === 'robe') { ext.KHR_materials_sheen = { sheenColorFactor: [0.03, 0.03, 0.03], sheenRoughnessFactor: 0.9 }; ext.KHR_materials_specular = { specularFactor: 0.08 }; }
  if (cls === 'skin') {
    ext.KHR_materials_sheen = { sheenColorFactor: [0.02, 0.012, 0.01], sheenRoughnessFactor: 0.7 };
    ext.KHR_materials_specular = { specularFactor: 0.25 }; ext.KHR_materials_ior = { ior: 1.4 };
    return { ext, extras: { skin_shading: { scatter: [lerp(0.62, 0.55, dark), lerp(0.38, 0.32, dark), lerp(0.3, 0.24, dark)], wrap: 0.28, translucency: lerp(0.12, 0.08, dark) } } };
  }
  if (cls === 'hair') { ext.KHR_materials_sheen = { sheenColorFactor: [0.08, 0.06, 0.05], sheenRoughnessFactor: 0.45 }; ext.KHR_materials_specular = { specularFactor: 0.15 }; }
  if (cls === 'leather') ext.KHR_materials_clearcoat = { clearcoatFactor: 0.12, clearcoatRoughnessFactor: 0.45 };
  if (cls === 'eye') { ext.KHR_materials_clearcoat = { clearcoatFactor: 0.8, clearcoatRoughnessFactor: 0.06 }; ext.KHR_materials_ior = { ior: 1.376 }; }
  if (cls === 'gem') ext.KHR_materials_clearcoat = { clearcoatFactor: 1, clearcoatRoughnessFactor: 0.05 };
  return { ext };
}

function material(glb, d, g) {
  const sh = shading(g.cls, d.dark ?? 0.2);
  const o = { ext: sh.ext, extras: sh.extras, rough: 1, normal: 1, metal: 1 };
  if (g.key === 'leather' && d.name === 'wayfarer') o.tint = [0.47, 0.37, 0.26];
  if (g.cls === 'skin') o.normal = 0.6;
  if (g.key === 'teeth') o.tint = [0.55, 0.465, 0.38];
  if (g.cls === 'eye') {
    o.normal = 0.3;
    if (d.name === 'guide') {
      o.tint = [0.68, 0.595, 0.52];
      o.ext.KHR_materials_clearcoat.clearcoatFactor = 0.24;
    } else if (g.glow) o.emissive = [2.5, 2.5, 2.5];
  }
  if (g.glow && g.cls !== 'eye') o.emissive = g.glow;
  if (g.cls === 'hair') { o.alphaMode = 'MASK'; o.alphaCutoff = 0.42; o.doubleSided = true; }
  if (g.cls === 'robe') o.doubleSided = true;
  // the cloth's material is the one the game tints per region and per keeper (view.c tint_outfit, tale.c tint_mat)
  const name = g.cls === 'outfit' ? 'outfit_outfit' : g.cls + '_' + g.key;
  return glb.pbr(name, TEX, g.set, o);
}

function load(name) {
  const pj = join(RDIR, name + '.json');
  if (!existsSync(pj)) throw new Error(`${pj} missing: run tools/chars/build-real-cast.sh`);
  const d = JSON.parse(readFileSync(pj, 'utf8'));
  const bin = readFileSync(join(RDIR, name + '.bin'));
  const view = (T, [off, n]) => new T(bin.buffer.slice(bin.byteOffset + off, bin.byteOffset + off + n * T.BYTES_PER_ELEMENT));
  for (const g of d.groups) {
    g.pos = view(Float32Array, g.pos); g.nrm = view(Float32Array, g.nrm); g.uv = view(Float32Array, g.uv);
    g.joints = view(Uint8Array, g.joints); g.weights = view(Float32Array, g.weights); g.idx = view(Uint32Array, g.idx);
    if (g.targets) g.targets = g.targets.map((t) => ({ pos: view(Float32Array, t.pos), nrm: view(Float32Array, t.nrm) }));
  }
  return d;
}

// Split a facial material without duplicating the entire set of shape keys.
function compactFace(g) {
  const ids = Array.from(new Set(g.idx));
  const index = new Map(ids.map((v, i) => [v, i]));
  const select = (a, n) => a.constructor.from({ length: n * ids.length },
    (_, i) => a[ids[Math.floor(i / n)] * n + i % n]);
  g.idx = Uint32Array.from(g.idx, v => index.get(v));
  for (const [name, n] of Object.entries({ pos: 3, nrm: 3, uv: 2, joints: 4, weights: 4 }))
    g[name] = select(g[name], n);
  g.targets = g.targets.map(t => ({ pos: select(t.pos, 3), nrm: select(t.nrm, 3) }));
}

// A fan of overlapping locks. Carry the jaw's speech motion down each
// lock, with the two beard springs taking over from the cheek at the tip.
function kingBeard(d, hair, face) {
  const pos = [], nrm = [], uv = [], idx = [], joints = [], weights = [], roots = [];
  const bones = ['Head', 'Beard0', 'Beard1'].map(n => d.bones.indexOf(n));
  if (bones.includes(-1)) throw Error('Missing beard chain');
  for (let k = -7; k <= 7; k++) {
    const side = k/7, edge = Math.abs(side);
    const x = .048*side, y = 1.547 + .028*edge**3;
    let z = 0, root;
    for (let j = 0; j < face.pos.length; j += 3) {
      if (Math.abs(face.pos[j]-x) < .006 && Math.abs(face.pos[j+1]-y) < .006 && face.pos[j+2] > z)
        z = face.pos[j+2], root = j;
    }
    if (!z) throw Error('Missing jaw anchor ' + k);
    for (let row = 0; row <= 6; row++) {
      const t = row/6, r = .009*(1-t*t)+.0006, bend = Math.min(1, t*2);
      for (let i = 0; i <= 6; i++) {
        const a = Math.PI*i/3, c = Math.cos(a), s = Math.sin(a), v = roots.length;
        roots.push(root);
        pos.push(x*(1-.52*t*t)+r*c, y-t*(.085-.018*edge+.004*Math.cos(4*k)),
          lerp(z-.009, .159-.024*edge, Math.sin(t*Math.PI*.68)) + r*s);
        nrm.push(c, 0, s);
        uv.push(.79+.009*(7+k)+.005*i, .54+.19*t);
        joints.push(...bones, 0);
        weights.push(1-bend, bend*(1-t), bend*t, 0);
        if (i && row) idx.push(v-8, v-7, v, v-8, v, v-1);
      }
    }
  }
  const append = (a, b) => {
    const out = new a.constructor(a.length+b.length);
    out.set(a); out.set(b, a.length);
    return out;
  };
  hair.idx = append(hair.idx, idx.map(i => i+hair.pos.length/3));
  for (const [key, values] of Object.entries({ pos, nrm, uv, joints, weights })) hair[key] = append(hair[key], values);
  hair.targets.forEach((target, i) => {
    const delta = face.targets[i].pos;
    target.pos = append(target.pos, roots.flatMap(j => [delta[j], delta[j+1], delta[j+2]]));
    target.nrm = append(target.nrm, new Float32Array(pos.length));
  });
}

function emit(name) {
  const d = load(name);
  d.name = name;
  if (name === 'guide' || name === 'emberking') {
    // The beard shell crosses the animated cheeks and chin. Keep
    // brows and lashes, which share the face atlas with the shell.
    const hair = d.groups.find(g => g.node === 'Face' && g.cls === 'hair');
    const keep = [];
    for (let i = 0; i < hair.idx.length; i += 3) {
      const tri = hair.idx.subarray(i, i + 3);
      if (!tri.every(v => hair.uv[v*2] >= 0.75 && hair.uv[v*2+1] >= 0.5)) keep.push(...tri);
    }
    hair.idx = Uint32Array.from(keep);
    // Inset the teeth behind the lips, preserving all speech targets.
    const face = d.groups.find(g => g.node === 'Face' && g.cls === 'skin');
    const teeth = [], skin = [];
    const dental = v => face.uv[v*2] < 0.068 && face.uv[v*2+1] >= 0.619 && face.uv[v*2+1] <= 0.683;
    for (let i = 0; i < face.idx.length; i += 3) {
      const tri = face.idx.subarray(i, i + 3);
      (tri.every(dental) ? teeth : skin).push(...tri);
    }
    if (!teeth.length) throw Error('Missing teeth for ' + name);
    face.idx = Uint32Array.from(skin);
    const dentalMesh = { ...face, key: 'teeth', idx: Uint32Array.from(teeth) };
    d.groups.push(dentalMesh);
    for (let v = 0; v < face.pos.length / 3; v++) {
      if (dental(v)) face.pos[v*3+2] -= 0.007;
    }
    compactFace(face);
    compactFace(dentalMesh);
    compactFace(hair);
    if (name === 'emberking') kingBeard(d, hair, face);
  }
  // The Wayfarer wears closed boots, trousers, sleeves and gloves. The
  // residual skin inside those layers breaks through when the pose bends.
  // Keep the collar, head and separate glove mesh intact.
  if (name === 'wayfarer') {
    const skin = d.groups.find(g => g.node === 'Body' && g.cls === 'skin');
    const collar = d.joints.Neck[1] - 0.065;
    const visible = [];
    for (let i = 0; i < skin.idx.length; i += 3) {
      const tri = skin.idx.subarray(i, i + 3);
      if (tri.some(v => skin.pos[3 * v + 1] >= collar)) visible.push(...tri);
    }
    skin.idx = Uint32Array.from(visible);
  }
  const glb = new Glb();
  const h = d.joints.Hips;
  const shift = [-h[0], 0, -h[2]]; // the hips over the origin
  const names = d.bones, world = {};
  for (const n of names) world[n] = [d.joints[n][0] + shift[0], d.joints[n][1], d.joints[n][2] + shift[2]];
  const s = d.scale ?? 1;
  const nodes = names.map((n) => glb.node({ name: n, translation: d.parents[n] ? sub(world[n], world[d.parents[n]]) : [0, world[n][1] * s, 0] }));
  glb.nodes[nodes[0]].scale = [s, s, s];
  names.forEach((n, i) => { const p = d.parents[n]; if (p) (glb.nodes[nodes[names.indexOf(p)]].children ||= []).push(nodes[i]); });
  const ibm = new Float32Array(names.length * 16);
  names.forEach((n, i) => { const w = world[n]; ibm.set([1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -w[0], -w[1], -w[2], 1], i * 16); });
  glb.skins.push({ name: 'Armature', inverseBindMatrices: glb.acc(ibm, 'MAT4', 5126, 0), joints: nodes, skeleton: nodes[0] });
  const mats = {}, byNode = { Body: [], Face: [], Hair: [] };
  for (const g of d.groups) {
    mats[g.key] ??= material(glb, d, g);
    const pos = Float32Array.from(g.pos, (v, i) => v + shift[i % 3]);
    const prim = { pos, nrm: g.nrm, uv: g.uv, joints: g.joints, weights: g.weights, idx: g.idx };
    if (g.targets) prim.targets = g.targets;
    byNode[g.node].push([prim, mats[g.key]]);
  }
  const meshNodes = [];
  for (const [node, prims] of Object.entries(byNode)) {
    if (!prims.length) continue;
    const tn = node === 'Face' ? d.targetNames : null;
    meshNodes.push(glb.node({ name: node, mesh: glb.mesh(`${name}_${node.toLowerCase()}`, prims, null, tn), skin: 0 }));
  }
  glb.sceneNodes.push(...meshNodes, nodes[0]);
  const path = join(OUT, name + '.glb');
  glb.write(path);
  writeFileSync(path + '.cwimport', CWIMPORT + `# the clips this figure plays (view.c ACTS and the locomotion)\nretarget.clips = ${clipsOf(name).join(' ')}\n` +
    '# its images as KTX2 (Basis Universal UASTC: about a byte a texel, compressed on the GPU as BC7 or ASTC)\ntexture.format = ktx2\ntexture.mode = uastc\n');
  // a robe open down the front: its front panels on chains of their own (tools/chars/robe-front.mjs)
  { const r = addRobeFront(readFileSync(path)); if (r) writeFileSync(path, r.glb); }
  console.log(name, 'tris', d.tris, 'bones', names.length, 'ankle', d.ankle.toFixed(4));
}

const only = process.argv.slice(2);
const ALL = ['wayfarer', 'warden', 'guide', 'raider', 'brute', 'lancer', 'thornwarden', 'tidecaller', 'emberking'];
for (const n of only.length ? only : ALL) emit(n);
