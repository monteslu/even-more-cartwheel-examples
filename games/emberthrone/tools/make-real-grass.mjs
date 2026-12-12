#!/usr/bin/env node
// make-real-grass.mjs: the grass the terrain scatters, from a photographed tuft (Poly Haven "Grass Medium 01", CC0:
// tools/real/src, its licence beside it) in place of the hand-made blades: each tuft three cut-out cards crossed at
// 60 degrees, leaning out a little, normals tipped up (a tuft lights like the ground it stands on). The scatter roots
// each tuft in the ground's colour (root_from_terrain) and varies its shade (tint_jitter). Writes
// assets/models/meadow_blades.glb (the lawn, green) and meadow_turf.glb (the short under-layer near the eye) and
// grass_dry.glb (the canyon's and the downs' dry tufts). Run:
//   node games/emberthrone/tools/make-real-grass.mjs
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { execFileSync } from 'node:child_process';
import { mkdirSync } from 'node:fs';
import { Glb } from './chars/gltf-writer.mjs';

const HERE = dirname(fileURLToPath(import.meta.url));
const ROOT = join(HERE, '..', '..', '..');
const TMP = join(ROOT, 'out', 'grass-tmp');
mkdirSync(TMP, { recursive: true });
const MOD = join(HERE, '..', 'assets', 'models');

function card(src, size) { // the card resized, alpha kept
  const out = join(TMP, `${src.split('/').pop().replace('.png', '')}-${size}.png`);
  // Retain the scan's dark blade veins under the meadow's cool sky fill.
  // Lift the shaded end of the green card while rolling off the dry tips.
  const grade = src.includes('_green_') ? [
    '-channel', 'RGB', '-gamma', '1.54', '-evaluate', 'multiply', '0.86', '+channel'
  ] : [];
  execFileSync('magick', [src, '-resize', `${size}x${size / 2}!`, ...grade, '-strip', out]);
  return out;
}
function tuft(file, tex, o) {
  let s = o.seed; const rnd = () => ((s = (s * 1103515245 + 12345) >>> 0) / 4294967296);
  const g = { pos: [], nrm: [], uv: [], col: [], idx: [] };
  for (let c = 0; c < o.cards; c++) {
    const a = (c / o.cards) * Math.PI + rnd() * 0.4, w = o.w * (0.85 + 0.3 * rnd()), h = o.h * (0.8 + 0.4 * rnd()), lean = o.lean * (rnd() - 0.5);
    const dx = Math.cos(a), dz = Math.sin(a), nx = -dz, nz = dx; // along the card, and its face
    const v0 = g.pos.length / 3;
    for (const [u, t] of [[0, 0], [1, 0], [1, 1], [0, 1]]) {
      const x = (u - 0.5) * w * dx + nx * lean * t * h, z = (u - 0.5) * w * dz + nz * lean * t * h;
      g.pos.push(x, t * h, z);
      const n = [nx * 0.3, 0.95, nz * 0.3], l = Math.hypot(...n);
      g.nrm.push(n[0] / l, n[1] / l, n[2] / l);
      g.uv.push(u, 1 - t);
      g.col.push(1, 1, 1, 1);
    }
    g.idx.push(v0, v0 + 1, v0 + 2, v0, v0 + 2, v0 + 3);
  }
  const glb = new Glb();
  const m = glb.material(o.name, 0.85, 0);
  glb.materials[m].pbrMetallicRoughness.baseColorTexture = { index: glb.tex(tex) };
  glb.materials[m].alphaMode = 'MASK', glb.materials[m].alphaCutoff = 0.4, glb.materials[m].doubleSided = true;
  delete g.col;
  glb.sceneNodes.push(glb.node({ name: o.name, mesh: glb.mesh(o.name, g, m) }));
  glb.write(file);
  console.log(`${o.name}: ${o.cards} cards, ${o.w} x ${o.h} m: ${file}`);
}
const SRC = join(HERE, 'real', 'src');
const green = card(join(SRC, 'grass_medium_01_tuftcard_green_1024x512.png'), 512), dry = card(join(SRC, 'grass_medium_01_tuftcard_dry_1024x512.png'), 512);
tuft(join(MOD, 'meadow_blades.glb'), green, { name: 'meadow_blades', cards: 3, w: 0.8, h: 0.42, lean: 0.25, seed: 7 });
tuft(join(MOD, 'meadow_turf.glb'), green, { name: 'meadow_turf', cards: 2, w: 0.5, h: 0.2, lean: 0.2, seed: 9 });
tuft(join(MOD, 'grass_dry.glb'), dry, { name: 'grass_dry', cards: 3, w: 0.8, h: 0.45, lean: 0.25, seed: 11 });
