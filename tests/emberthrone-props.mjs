// emberthrone props: the generated props (tools/ai-props: barrel, crate, sacks, brazier, pillar) as the world places
// them. Each glb's lowest point is on y = 0 (the world seats a prop's origin on the ground: anything under it sinks,
// anything over it floats), its base touches the floor across a real stance (not on one point: it would rock),
// its footprint is within a few centimetres of the blocking box world.c gives it (so the hero meets the prop, not air
// or a mesh inside a wall of nothing), and it keeps to its triangle budget. CONTROL that must fail: the same checks on
// the barrel lifted 5 cm, and on the crate stood on one corner vertex.
//
//   node tests/emberthrone-props.mjs
import { readFileSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const MOD = join(ROOT, 'games/emberthrone/assets/models');
// the blocking box (world.c: dress() for the barrel, crate and sacks; the brazier and pillar tables): half width, height;
// the scale the world draws it at; the triangle budget
const PROPS = {
  barrel: { hr: 0.4, h: 0.83, scale: 1, tris: 6000 },
  crate: { hr: 0.38, h: 0.62, scale: 1, tris: 4000 },
  sacks: { hr: 0.42, h: 0.58, scale: 1, tris: 6000 },
  brazier: { hr: 0.5, h: 1.0, scale: 1, tris: 8000 },
  pillar: { hr: 0.45, h: 4.6, scale: 1, tris: 7000, base: 0.55 },
};

function positions(file) {
  const b = readFileSync(file);
  const jl = b.readUInt32LE(12), j = JSON.parse(b.subarray(20, 20 + jl).toString());
  const bin = b.subarray(20 + jl + 8);
  const pts = [];
  let tris = 0;
  for (const m of j.meshes) for (const p of m.primitives) {
    const a = j.accessors[p.attributes.POSITION], bv = j.bufferViews[a.bufferView];
    const st = bv.byteStride || 12, off = (bv.byteOffset || 0) + (a.byteOffset || 0);
    for (let i = 0; i < a.count; i++) pts.push([0, 1, 2].map((k) => bin.readFloatLE(off + i * st + k * 4)));
    tris += (p.indices !== undefined ? j.accessors[p.indices].count : a.count) / 3;
  }
  return { pts, tris };
}
function check(name, P, pts, tris) {
  const bad = [];
  const lo = [0, 1, 2].map((k) => Math.min(...pts.map((p) => p[k]))), hi = [0, 1, 2].map((k) => Math.max(...pts.map((p) => p[k])));
  if (Math.abs(lo[1]) > 0.001) bad.push(`lowest point at y ${lo[1].toFixed(3)} (floats or sinks)`);
  const base = pts.filter((p) => p[1] < lo[1] + 0.02);
  const rx = Math.max(...base.map((p) => p[0])) - Math.min(...base.map((p) => p[0]));
  const rz = Math.max(...base.map((p) => p[2])) - Math.min(...base.map((p) => p[2]));
  const fx = hi[0] - lo[0], fz = hi[2] - lo[2];
  if (rx < 0.4 * fx || rz < 0.4 * fz) bad.push(`stands on a narrow base (${rx.toFixed(2)} x ${rz.toFixed(2)} m of ${fx.toFixed(2)} x ${fz.toFixed(2)})`);
  // the footprint against the box: the box's half width reaches at least 80% of the prop's half extent on each axis
  // (the box turns with the prop), and the prop's core is not smaller than the box by more than 10 cm a side
  const half = (P.base ?? Math.max(fx, fz) / 2) * P.scale;
  if (P.hr < 0.75 * Math.max(fx, fz) / 2 * P.scale) bad.push(`blocking box half width ${P.hr} under 75% of the prop's ${(Math.max(fx, fz) / 2).toFixed(2)}`);
  if (P.hr > half + 0.1) bad.push(`blocking box half width ${P.hr} wider than the prop's ${half.toFixed(2)} by over 10 cm`);
  const h = hi[1] - lo[1];
  if (P.h > h * P.scale + 0.15) bad.push(`blocking box ${P.h} m tall over a ${h.toFixed(2)} m prop`);
  if (tris > P.tris) bad.push(`${tris} triangles over the budget ${P.tris}`);
  return { bad, line: `${name}: ${tris} triangles, ${fx.toFixed(2)} x ${h.toFixed(2)} x ${fz.toFixed(2)} m, base ${rx.toFixed(2)} x ${rz.toFixed(2)} m` };
}
let fail = 0;
const got = {};
for (const [name, P] of Object.entries(PROPS)) {
  const { pts, tris } = positions(join(MOD, name + '.glb'));
  got[name] = { pts, tris };
  const r = check(name, P, pts, tris);
  if (r.bad.length) { fail++; console.log(`FAIL ${r.line}\n  ${r.bad.join('\n  ')}`); } else console.log(`ok   ${r.line}`);
}
// controls
const lifted = got.barrel.pts.map((p) => [p[0], p[1] + 0.05, p[2]]);
const c1 = check('barrel lifted 5 cm', PROPS.barrel, lifted, got.barrel.tris);
const lo = Math.min(...got.crate.pts.map((p) => p[1]));
const corner = got.crate.pts.reduce((a, p) => (p[0] + p[2] < a[0] + a[2] ? p : a));
const tipped = got.crate.pts.map((p) => (p === corner ? [p[0], lo - 0.05, p[2]] : p)).map((p) => [p[0], p[1] + 0.05 - lo, p[2]]); // re-seated on the corner
const c2 = check('crate on one corner', PROPS.crate, tipped, got.crate.tris);
for (const c of [c1, c2]) {
  if (!c.bad.length) { fail++; console.log(`FAIL control passed: ${c.line}`); } else console.log(`ok   control fails as it must: ${c.line.split(':')[0]}: ${c.bad[0]}`);
}
process.exit(fail ? 1 : 0);
