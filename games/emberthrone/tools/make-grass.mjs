// The meadow's grass (assets/models/meadow_blades.glb: curved tufts with a far level of their own, engineTuft and
// writeLods below) and its short turf (assets/models/meadow_turf.glb), drawn by the Grass and Turf scatter layers
// (assets/scenes/main.cwscene): the turf thirty-six fine blades a hand high, curled over, spread over a disc of 20 cm,
// filling the ground between the tufts near the eye.
//
// makeBlades: a clump of curved, tapered blades. Each blade is a strip of `seg` segments to a point: it leaves the ground
// leaning a little out of the clump and arches over along its length (its angle from upright grows with the length to a
// power, so the bend is in the upper half, as a real blade's is), a few drooping past level; it twists a little about its
// spine; its width swells just above the root and tapers to the tip. Heights run from short to tall with most in the
// middle; widths, leans, bends and shades all vary blade by blade, a few blades drier at the tip. Normals lean up and,
// across the blade, toward each edge (`edge`: a rounded blade, not a flat card, lit softly from either side). Every
// triangle is in the index both ways round on the same vertices, with the same normals (a front-side material: no
// flipped dark back face, the program state the engine's GRASS draws with). Colours are linear vertex colours over a
// white material: a dark root (the scatter's root_from_terrain takes the lower part to the ground's colour anyway) to a
// lighter, slightly yellower tip.
//
// (Tufts of twenty makeBlades blades, 1 to 2 cm wide and 16 to 60 cm tall, replaced the engine's GRASS tufts for a while:
// on tests/emberthrone-grass-walk.mjs they shimmered twice as much in motion; the meadow's curved tufts start from the
// engine tuft's proportions instead.)
//
//   node games/emberthrone/tools/make-grass.mjs
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { save } from './chars/texlib.mjs';
import { Glb } from './chars/gltf-writer.mjs';

const HERE = dirname(fileURLToPath(import.meta.url));
const MODELS = join(HERE, '..', 'assets', 'models');
const s2l = (c) => (c <= 0.04045 ? c / 12.92 : Math.pow((c + 0.055) / 1.055, 2.4));
const lin = (c) => c.map((v) => s2l(v / 255));
const norm = (v) => { const l = Math.hypot(...v) || 1; return v.map((x) => x / l); };
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];

/**
 * @param {object} o
 * @param {number} o.blades @param {number} o.seg segments a blade @param {number} o.seed
 * @param {[number, number]} o.height metres, shortest and tallest @param {[number, number]} o.width metres at the widest
 * @param {number} o.clump radius of the clump's roots @param {[number, number]} o.tilt start angle from upright, radians
 * @param {[number, number]} o.arch the extra angle the blade turns over by its tip, radians
 * @param {number} o.droop share of blades that arch past level @param {number} [o.edge] how far the normals lean to the edges: 0.25
 * @param {number[]} o.root @param {number[]} o.tip @param {number[]} o.dry sRGB 0..255
 */
export function makeBlades(o) {
  let s = o.seed;
  const rnd = () => ((s = (Math.imul(s, 1103515245) + 12345) >>> 0) / 4294967296);
  const root = lin(o.root), tipA = lin(o.tip), dry = lin(o.dry);
  const g = { pos: [], nrm: [], col: [], idx: [] };
  const vert = (p, n, c) => { g.pos.push(...p); g.nrm.push(...n); g.col.push(c[0], c[1], c[2], 1); return g.pos.length / 3 - 1; };
  for (let b = 0; b < o.blades; b++) {
    // where it grows and which way it leans: mostly out of the clump, never all the same way
    const a0 = ((b + rnd() * 0.8) / o.blades) * Math.PI * 2, r0 = o.clump * Math.sqrt(rnd());
    const ox = r0 * Math.cos(a0), oz = r0 * Math.sin(a0);
    const az = a0 + (rnd() - 0.5) * 1.4, out = [Math.cos(az), 0, Math.sin(az)];
    // height: most in the middle, a few short and a few tall (the mean of two draws)
    const h = o.height[0] + (o.height[1] - o.height[0]) * (0.5 * (rnd() + rnd()));
    const w = o.width[0] + (o.width[1] - o.width[0]) * rnd();
    const t0 = o.tilt[0] + (o.tilt[1] - o.tilt[0]) * rnd();
    const droop = rnd() < o.droop;
    const t1 = t0 + (droop ? o.arch[1] + 0.35 * rnd() : o.arch[0] + (o.arch[1] - o.arch[0]) * rnd());
    const pw = (o.pw ?? 1.6) + 0.8 * rnd(); // where the bend sits: a higher power keeps the lower blade straighter
    const twist = (rnd() - 0.5) * (o.twist ?? 1.2); // radians about the spine over the length
    const isDry = rnd() < 0.15, shade = 0.82 + 0.3 * rnd(), hue = rnd();
    const tip = tipA.map((v, k) => (isDry ? v + (dry[k] - v) * 0.8 : v * (0.92 + 0.16 * hue) + (k === 2 ? 0.004 * (1 - hue) : 0)));
    // the spine by arc length: N steps of h / N, the angle from upright th(t) = t0 + (t1 - t0) t^pw
    const N = o.seg, step = h / N, pts = [[ox, 0, oz]], tang = [];
    for (let i = 0; i <= N; i++) {
      const t = i / N, th = t0 + (t1 - t0) * Math.pow(t, pw);
      tang.push([out[0] * Math.sin(th), Math.cos(th), out[2] * Math.sin(th)]);
      if (i < N) {
        const tm = (i + 0.5) / N, thm = t0 + (t1 - t0) * Math.pow(tm, pw), p = pts[i];
        pts.push([p[0] + out[0] * Math.sin(thm) * step, p[1] + Math.cos(thm) * step, p[2] + out[2] * Math.sin(thm) * step]);
      }
    }
    const base = [];
    for (let i = 0; i <= N; i++) {
      const t = i / N;
      // across the blade: the horizontal side, turned about the spine by the twist so far
      const side0 = [-out[2], 0, out[0]], fn0 = norm(cross(tang[i], side0)), a = twist * t;
      const side = side0.map((v, k) => v * Math.cos(a) + fn0[k] * Math.sin(a));
      let fn = norm(cross(tang[i], side)); if (fn[1] < 0) fn = fn.map((v) => -v);
      // width: swells to its widest a fifth of the way up, then tapers to the point
      const hw = i === N ? 0 : 0.5 * w * (t < 0.2 ? 0.7 + 1.5 * t : Math.pow((1 - t) / 0.8, 0.85));
      const c = root.map((v, k) => (v + (tip[k] - v) * Math.pow(t, 0.75)) * shade);
      const ring = [];
      for (const sg of i === N ? [0] : [-1, 1]) {
        // the normal: the face's, leant toward its edge (a rounded blade), then bent most of the way up
        const e = fn.map((v, k) => v + side[k] * sg * (o.edge ?? 0.25)), up = norm([e[0] * 0.45, e[1] * 0.45 + 0.8, e[2] * 0.45]);
        ring.push(vert(pts[i].map((v, k) => v + side[k] * hw * sg), up, c));
      }
      base.push(ring);
    }
    const tri = (a, bb, c) => g.idx.push(a, bb, c, a, c, bb); // both ways round
    for (let i = 0; i < N; i++) {
      const [l0, r0i] = base[i], nx = base[i + 1];
      if (nx.length === 2) { tri(l0, r0i, nx[1]); tri(l0, nx[1], nx[0]); } else tri(l0, r0i, nx[0]);
    }
  }
  return g;
}

// a mesh with an authored far level of detail: the near blades and the far ones in one vertex buffer, the near ones'
// triangles the primitive's index, the far ones' its extras.cw_lods (the engine's glTF LOD chain, cartwheel-engine
// src/resource/gltf.c; its .cwimport keeps cwpack from dropping the far vertices or simplifying the near ones)
function writeLods(name, near, far, rough) {
  const nv = near.pos.length / 3, g = { pos: [...near.pos, ...far.pos], nrm: [...near.nrm, ...far.nrm], col: [...near.col, ...far.col], idx: near.idx };
  const glb = new Glb();
  const mat = glb.material(name, rough, 0), mi = glb.mesh(name, g, mat);
  const farIdx = glb.acc(new Uint16Array(far.idx.map((i) => i + nv)), 'SCALAR', 5123, 34963);
  glb.meshes[mi].primitives[0].extras = { cw_lods: [{ indices: farIdx, error: 0.05 }] };
  glb.sceneNodes.push(glb.node({ name, mesh: mi }));
  const file = join(MODELS, `${name}.glb`);
  glb.write(file);
  console.log(`ok   ${name}  near ${nv} vertices, ${near.idx.length / 6} triangles a side; far ${far.pos.length / 3} vertices, ${far.idx.length / 6} triangles a side: ${file}`);
}

function write(name, g, rough) {
  const glb = new Glb();
  const mat = glb.material(name, rough, 0);
  glb.sceneNodes.push(glb.node({ name, mesh: glb.mesh(name, g, mat) }));
  const file = join(MODELS, `${name}.glb`);
  glb.write(file);
  console.log(`ok   ${name}  ${g.pos.length / 3} vertices, ${g.idx.length / 6} triangles a side: ${file}`);
}

// colours: the engine's GRASS tuft times the meadow's tint (0.42, 0.52, 0.26), in sRGB, a touch brighter at the tip
const ROOT = [34, 58, 12], TIP = [74, 122, 30], DRY = [128, 128, 52];
if (process.argv.includes('--legacy')) write('meadow_turf', makeBlades({ blades: 36, seg: 2, seed: 19, height: [0.08, 0.2], width: [0.012, 0.022], clump: 0.2,
  tilt: [0.2, 0.6], arch: [0.4, 1.2], droop: 0.3, root: ROOT, tip: [66, 112, 28], dry: DRY }), 1);

// the engine's GRASS tuft (cartwheel-engine src/terrain/terrain_node.c tuft()), its colours times the meadow's tint, so a
// development set can start from exactly what the engine draws: `blades` blades of `seg` segments, `width` at the root,
// leaning out by a share of the height that grows with its square; `curl` (0: the engine's) bends the upper blade over
// further, its angle from upright growing with the height to the power `pw`
const TINT = [0.42, 0.52, 0.26];
function tuftU(b, k) {
  let h = (Math.imul(b, 0x9e3779b1) ^ Math.imul(k, 0x85ebca77)) >>> 0;
  h ^= h >>> 15; h = Math.imul(h, 0x2c1b3c6d) >>> 0; h ^= h >>> 12; h = Math.imul(h, 0x297a2d39) >>> 0; h ^= h >>> 15;
  return (h >>> 8) / 16777216;
}
// two faces of different blades nearly in one plane where they overlap fight for the depth (tests/coplanar.mjs: facing
// within 0.999, corners within 1 mm of the other's plane; 2 mm here, for a tuft scaled down to half): a blade arched over
// can lay its upper part along a neighbour's lower part. Such a blade is turned about its root (0.2 rad at a time) until
// none of its faces lies so on an earlier blade's.
const sub3 = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]], dot3 = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
const cross3 = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
function triOf(P, i0, i1, i2) {
  const a = P.slice(i0 * 3, i0 * 3 + 3), b = P.slice(i1 * 3, i1 * 3 + 3), c = P.slice(i2 * 3, i2 * 3 + 3), n = cross3(sub3(b, a), sub3(c, a)), l = Math.hypot(...n);
  return l < 1e-12 ? null : { p: [a, b, c], n: n.map((x) => x / l) };
}
// two faces facing within 0.999 of each other: where they overlap, seen along the first's normal (the second clipped to
// the first, Sutherland-Hodgman), how far apart their planes are at the overlap's corners; a fight when all are within
// 2 mm (faces crossing at a shallow angle fight along the crossing)
// (the check at the tuft's own height and squashed to 0.6, 0.35 and 0.2 of it: TerrainScatter3D's DITHER crossfade lowers
// a tuft to a fifth of its height as it changes level, and lowered blades lie nearer each other's planes; 6 mm, the
// coplanar check's tolerance a few metres off)
const SQUASH = [1, 0.6, 0.35, 0.2];
let FIGHT_TOL = 0.006;
function fights(A, B) {
  if (Math.abs(dot3(A.n, B.n)) < 0.999) return false;
  const u = norm(Math.abs(A.n[0]) < 0.9 ? cross3(A.n, [1, 0, 0]) : cross3(A.n, [0, 1, 0])), v = cross3(A.n, u);
  const pa = A.p.map((p) => [dot3(p, u), dot3(p, v)]);
  let poly = B.p.map((p) => [dot3(p, u), dot3(p, v)]);
  const ccw = (pa[1][0] - pa[0][0]) * (pa[2][1] - pa[0][1]) - (pa[1][1] - pa[0][1]) * (pa[2][0] - pa[0][0]) > 0;
  for (let k = 0; k < 3 && poly.length; k++) {
    const e0 = pa[k], e1 = pa[(k + 1) % 3], side = (q) => ((e1[0] - e0[0]) * (q[1] - e0[1]) - (e1[1] - e0[1]) * (q[0] - e0[0])) * (ccw ? 1 : -1);
    const out = [];
    for (let i = 0; i < poly.length; i++) {
      const p = poly[i], q = poly[(i + 1) % poly.length], sp = side(p), sq = side(q);
      if (sp >= 0) out.push(p);
      if ((sp >= 0) !== (sq >= 0)) { const t = sp / (sp - sq); out.push([p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t]); }
    }
    poly = out;
  }
  if (poly.length < 3) return false;
  let area = 0;
  for (let i = 0; i < poly.length; i++) { const p = poly[i], q = poly[(i + 1) % poly.length]; area += p[0] * q[1] - q[0] * p[1]; }
  if (Math.abs(area) / 2 < 1e-9) return false;
  const dA = dot3(A.n, A.p[0]), dB = dot3(B.n, B.p[0]), nn = dot3(B.n, A.n);
  return poly.every(([x, y]) => { const p0 = [u[0] * x + v[0] * y + A.n[0] * dA, u[1] * x + v[1] * y + A.n[1] * dA, u[2] * x + v[2] * y + A.n[2] * dA]; return Math.abs((dB - dot3(B.n, p0)) / nn) < FIGHT_TOL; });
}
export function engineTuft(o) {
  const g = { pos: [], nrm: [], col: [], idx: [] }, done = SQUASH.map(() => []);
  for (let bi = 0; bi < o.blades; bi++) {
    for (let turn = 0, k = 0; ; turn += 0.2, k++) {
      const bl = { pos: [], nrm: [], col: [], idx: [] };
      tuftBlade(o, bi, turn, bl, g.pos.length / 3);
      const all = [...g.pos, ...bl.pos], mine = SQUASH.map((sq) => {
        const P = all.map((x, i) => (i % 3 === 1 ? x * sq : x)), out = [];
        for (let t = 0; t < bl.idx.length; t += 6) { const q = triOf(P, bl.idx[t], bl.idx[t + 1], bl.idx[t + 2]); if (q) out.push(q); }
        return out;
      });
      if (k < 30 && mine.some((m, j) => m.some((a) => done[j].some((b) => fights(a, b))))) continue;
      if (k >= 30) console.warn(`make-grass: blade ${bi} still lies on another`);
      g.pos.push(...bl.pos), g.nrm.push(...bl.nrm), g.col.push(...bl.col), g.idx.push(...bl.idx);
      mine.forEach((m, j) => done[j].push(...m));
      break;
    }
  }
  return g;
}
function tuftBlade({ blades, seg, width, curl = 0, pw = 2, colour = 1, overMul = 1, dryShare = 0.18, vary = 0.3, first = 0, maxTilt = 9 }, bi, turn, g, base0) {
  {
    const b = bi + first; // (a far level from blades of its own: one from the same numbers as the near level would grow
    // from the same roots the same way, its lower part in the plane of the near blade's, the two fighting for the depth)
    const r0 = 0.09 * Math.sqrt(tuftU(b, 1)), a0 = (2 * Math.PI * (bi + tuftU(b, 2) * 0.6)) / blades;
    const ox = r0 * Math.cos(a0), oz = r0 * Math.sin(a0), la = a0 + (tuftU(b, 3) - 0.5) * 1.6, ldx = Math.cos(la + turn), ldz = Math.sin(la + turn), sx = -ldz, sz = ldx;
    const hgt = 0.3 + 0.3 * tuftU(b, 4), over = overMul * hgt * (0.18 + 0.42 * tuftU(b, 5)), w = width * (0.75 + 0.5 * tuftU(b, 6));
    const dry = tuftU(b, 7) < dryShare, root = [0.04, 0.075, 0.018], tip = [dry ? 0.28 : 0.14, 0.27, dry ? 0.08 : 0.05].map((v) => v * colour), v = 1 - vary / 2 + vary * tuftU(b, 8);
    const base = base0 + g.pos.length / 3;
    // the spine: the engine's (curl 0), or arched over in its upper part by an extra angle growing as t^pw
    let P = [ox, 0, oz];
    const pts = [], tans = [];
    for (let i = 0; i <= seg; i++) {
      const t = i / seg;
      let px = ox + ldx * over * t * t, pz = oz + ldz * over * t * t, py = hgt * (t - 0.22 * (over / hgt) ** 2 * t * t);
      let tx = ldx * over * 2 * t, tz = ldz * over * 2 * t, ty = hgt * (1 - 0.44 * (over / hgt) ** 2 * t);
      if (curl > 0) { // integrate a spine whose angle from upright is the engine's plus curl * t^pw
        if (i > 0) {
          const tm = (i - 0.5) / seg, th = Math.min(maxTilt, Math.atan2(2 * over * tm, hgt * (1 - 0.44 * (over / hgt) ** 2 * tm)) + curl * tm ** pw), step = hgt / seg;
          P = [P[0] + ldx * Math.sin(th) * step, P[1] + Math.cos(th) * step, P[2] + ldz * Math.sin(th) * step];
        }
        [px, py, pz] = P;
        const th = Math.min(maxTilt, Math.atan2(2 * over * t, hgt * (1 - 0.44 * (over / hgt) ** 2 * t)) + curl * t ** pw);
        tx = ldx * Math.sin(th), ty = Math.cos(th), tz = ldz * Math.sin(th);
      }
      pts.push([px, py, pz]); tans.push([tx, ty, tz]);
    }
    for (let i = 0; i <= seg; i++) {
      const t = i / seg, [px, py, pz] = pts[i], [tx, ty, tz] = tans[i];
      let fn = [ty * sz, tz * sx - tx * sz, -ty * sx];
      if (fn[1] < 0) fn = fn.map((q) => -q);
      fn = norm(fn);
      const n = norm([fn[0] * 0.45, fn[1] * 0.45 + 0.8, fn[2] * 0.45]);
      const c = root.map((r, q) => (r + (tip[q] - r) * t ** 0.8) * v * TINT[q]);
      const hw = i === seg ? 0 : w * 0.5 * (1 - t) ** 0.7;
      for (const sg of i === seg ? [0] : [-1, 1]) { g.pos.push(px + sx * hw * sg, py, pz + sz * hw * sg); g.nrm.push(...n); g.col.push(...c, 1); }
    }
    for (let i = 0; i < seg; i++) {
      const l0 = base + 2 * i, r0i = l0 + 1;
      const q = i + 1 < seg ? [l0, r0i, l0 + 3, l0, l0 + 3, l0 + 2] : [l0, r0i, base + 2 * seg];
      for (let e = 0; e < q.length; e += 3) g.idx.push(q[e], q[e + 1], q[e + 2], q[e], q[e + 2], q[e + 1]);
    }
  }
  return g;
}

// the meadow's grass (assets/models/meadow_blades.glb, the Grass scatter layer's mesh, set in assets/scenes/main.cwscene
// so it loads with the scene): the engine's tuft curved over. Twelve blades of four segments, 2.6 to 4.3 cm wide, each
// turning over through its upper half (1.4 radians more than the engine's by its tip, growing as the height share to
// the 2.4, but never more than 1.25 radians from upright: a blade laid flat lies in the plane of the same blade of a
// neighbouring tuft turned the same way, and the two fight for the depth), no blade lying on another (fights above),
// few drier blades (8%) and each blade's shade varied by 16% (the scatter's tint_jitter varies each tuft).
// Its far level (from the layer's lod_distance) is six wide blades of two segments curved over the same way, drawn
// from the same vertex buffer (writeLods). On tests/emberthrone-grass-walk.mjs this tuft shimmers less in motion than
// the engine's (flicker excess 4.05 against 4.5 on GL and WebGPU); the straight engine tuft drawn from a glTF the same
// way does worse (6.6), and the more each blade curves over, the calmer the field (no curl 6.6, 0.5 rad 5.6, 0.8 4.97,
// 1.1 4.71, 1.4 with the quieter shades and the curved far level 3.89, laid no flatter than 1.25 rad 4.05).
const NEAR = { blades: 12, seg: 4, width: 0.034, curl: 1.4, pw: 2.4, dryShare: 0.08, vary: 0.16, maxTilt: 1.25 };
const FAR = { blades: 6, seg: 2, width: 0.05, curl: 0.6, pw: 2, overMul: 1.6, dryShare: 0.08, vary: 0.16, first: 100, maxTilt: 1.25 };
if (process.argv.includes('--legacy')) writeLods('meadow_blades', engineTuft(NEAR), engineTuft(FAR), 1);

// Oat grass on the verges, taller and paler than the understory.
// Far tufts cover the same area with fewer, wider blades.
// A curled leaf with a serrated edge and veins branching from the midrib.
const leaf = new Uint8Array(96 * 96 * 4);
for (let y = 0; y < 96; y++) for (let x = 0; x < 96; x++) {
  const t = y / 85, u = x - 46 - 8 * Math.sin(t * 3.9);
  const width = 21 * Math.max(0, Math.sin(Math.PI * t)) ** 0.87 * (0.68 + t * 0.52) + Math.sin(y * 1.8);
  const vein = Math.abs(u) < 1 || Math.abs(Math.sin((y + Math.abs(u) * 0.85) * 0.34)) < 0.09;
  const k = vein ? 0.76 : u < 0 ? 1 : 0.88;
  const inside = t < 1 ? Math.abs(u) <= width : Math.abs(u) <= 0.8;
  leaf.set([255 * k, (165 + 52 * (1 - t)) * k, 62 * k, inside ? 255 : 0], (96 * y + x) * 4);
}
save(join(MODELS, '../textures/fx/beech.png'), 96, 96, 4, leaf);

// A split down the spine catches light on the rolled side of each leaf.
const litter = { pos: [], nrm: [], col: [], idx: [] };
for (let i = 0; i < 11; i++) {
  const a = i * 2.4, x = 0.136 * Math.sqrt(i) * Math.cos(a), z = 0.13 * Math.sqrt(i) * Math.sin(a);
  const c = Math.cos(3 * a), s = Math.sin(3 * a);
  const v = litter.pos.length / 3;
  const rgb = lin([[157, 96, 46], [129, 74, 36], [198, 134, 61], [99, 57, 36]][i % 4]);
  for (const [u, y, w] of [[-0.082, 0.012, 0], [0, 0.008, 0], [0.074, 0.018, 0], [0, 0.015, -0.035], [0, 0.025, 0.036]]) {
    litter.pos.push(x + 0.8 * (c * u - s * w), y * (1.2 + .56 * Math.sin(i * 2.3)) + .18 * u * Math.cos(i * 3.7) + .007, z + 0.8 * (s * u + c * w));
    litter.nrm.push(0, 1, 0);
    litter.col.push(...rgb.map(channel => channel * (w > 0 ? 1.1 : 0.8)), 1);
  }
  litter.idx.push(v,v+1,v+3, v+1,v+2,v+3, v,v+4,v+1, v+1,v+4,v+2);
}
write('beech_litter', litter, 1);

const oats = { blades: 20, seg: 3, seed: 721, height: [0.32, 0.86], width: [0.019, 0.038],
  clump: 0.32, tilt: [0.08, 0.38], arch: [0.38, 1.18], droop: 0.12,
  root: [38, 52, 32], tip: [139, 137, 64], dry: [201, 159, 87] };
writeLods('verge_oats', makeBlades(oats), makeBlades({ ...oats, blades: 7, seg: 2, width: [0.05, 0.075] }), 1);
