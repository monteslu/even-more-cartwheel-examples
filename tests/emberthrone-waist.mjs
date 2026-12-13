// node tests/emberthrone-waist.mjs <hair run>/tidecaller-on
// Use the same model and poses as emberthrone-hair. Look down through the
// belt from above, in hip space, including at the top of the knee lift.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { join } from 'node:path';
import { readGlb, prims, skinVerts, skinMats } from './lib/robe-legs.mjs';

const dir = process.argv[2];
assert.ok(dir, 'supply a tidecaller-on directory with robe.glb and poses.json');
const model = readGlb(join(dir, 'robe.glb'));
const { bones, poses } = JSON.parse(readFileSync(join(dir, 'poses.json')));
const hips = model.j.skins[0].joints.findIndex(n => model.j.nodes[n].name === 'Hips');
assert.ok(hips >= 0 && poses.length >= 360);
const parts = prims(model);
const belt = parts.find(p => p.mat === 'leather_leather');
const tunic = parts.find(p => p.mat === 'outfit_outfit');
const height = .9945; // middle of the belt in the bind mesh, metres
const directions = Array.from({ length: 120 }, (_, i) => {
  const a = (i + .2) * 2 * Math.PI / 120;
  return [Math.sin(a), Math.cos(a)];
});

// Intersect each triangle with the horizontal plane, then intersect
// that segment with the rays. Keep the first surface in each direction.
function radii(part, mats) {
  const v = skinVerts(part, mats, Array.from({ length: part.P.length / 3 }, (_, i) => i));
  const m = mats[hips], scale2 = m[0] ** 2 + m[4] ** 2 + m[8] ** 2;
  for (let i = 0; i < v.length; i += 3) {
    const x = v[i] - m[3], y = v[i+1] - m[7], z = v[i+2] - m[11];
    for (let j = 0; j < 3; j++) v[i+j] = (x*m[j] + y*m[j+4] + z*m[j+8]) / scale2;
  }
  const hits = directions.map(() => Infinity);
  for (let i = 0; i < part.I.length; i += 3) {
    const seg = [];
    for (let j = 0; j < 3; j++) {
      const a = 3*part.I[i+j], b = 3*part.I[i+(j+1)%3];
      if ((v[a+1] < height) === (v[b+1] < height)) continue;
      const t = (height - v[a+1]) / (v[b+1] - v[a+1]);
      seg.push([v[a] + t*(v[b]-v[a]), v[a+2] + t*(v[b+2]-v[a+2])]);
    }
    if (seg.length !== 2) continue;
    const [[x,z],[u,w]] = seg;
    directions.forEach(([dx,dz], k) => {
      const a = x*dz - z*dx, b = u*dz - w*dx;
      if ((a < 0) === (b < 0)) return;
      const t = a/(a-b), r = (x+t*(u-x))*dx + (z+t*(w-z))*dz;
      if (r > 0) hits[k] = Math.min(hits[k], r);
    });
  }
  return hits;
}

// Recess the lining into the outer leather again, leaving the visible
// buckle, the garment and the animation alone.
const thin = { ...belt, P: Float32Array.from(belt.P) };
const normals = model.acc(belt.N);
for (let i = 0; i < thin.P.length; i += 3) {
  const p = thin.P;
  if (p[i+1] < .95 || Math.abs(normals[i+1]) > .9 || p[i]*normals[i]+p[i+2]*normals[i+2] >= 0) continue;
  p[i] *= 4;
  p[i+2] *= 4;
}
let control = 0, gap = -Infinity;
for (const row of poses) {
  const mats = skinMats(model, bones, row);
  const inner = radii(belt, mats), outer = radii(tunic, mats), recessed = radii(thin, mats);
  for (let i = 0; i < directions.length; i++) {
    assert.ok(Number.isFinite(inner[i]+outer[i]+recessed[i]), 'missing waist surface at tick '+row[0]);
    gap = Math.max(gap, inner[i]-outer[i]);
    if (recessed[i] > outer[i]) control++;
  }
}
assert.ok(gap <= 0, 'gap at the waist of '+gap*1000+' mm');
assert.ok(control > 0, 'recessed lining went undetected');
console.log('ok   waist overlap at least', (-1000*gap).toFixed(2), 'mm over', poses.length*directions.length, 'rays');
console.log('ok   control exposed', control, 'gaps');
