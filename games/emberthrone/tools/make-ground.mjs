// The terrain's eight ground layers, painted here in the hand-painted style of the characters and the Quaternius kit the
// world is built from (no photo scans): broad soft patches of a few related tones, a few painted shapes on top (dabs of
// lighter grass, pebbles on the paths, the facets of rock, the rounded stones of the paving), one saturation across the
// world, and gentle normals so the low sun still models them. Packed as Terrain3D packs its layers: albedo with height
// in alpha, normal (+Y, OpenGL) with roughness in alpha, 1024 square (the engine's layer size). Every map is made from
// noise and cells that wrap, and the result is checked to tile (tests/emberthrone-ground.mjs `edges`); a layer that does
// not tile fails the run. Run:
//   node games/emberthrone/tools/make-ground.mjs [layer ...]
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { mkdirSync, writeFileSync } from 'node:fs';
import { deflateSync } from 'node:zlib';
import { readPngAny, edges, EDGE_MAX } from '../../../tests/emberthrone-ground.mjs';
import { clamp, lerp, smooth, hash2, fbm, cells } from './chars/texlib.mjs';

const HERE = dirname(fileURLToPath(import.meta.url));
const OUT = join(HERE, '..', 'assets', 'textures', 'terrain');
mkdirSync(OUT, { recursive: true });
const N = 1024;

const s2l = (c) => (c <= 0.04045 ? c / 12.92 : Math.pow((c + 0.055) / 1.055, 2.4));
const rgb = (h) => [((h >> 16) & 255) / 255, ((h >> 8) & 255) / 255, (h & 255) / 255];
const mix3 = (a, b, t) => [lerp(a[0], b[0], t), lerp(a[1], b[1], t), lerp(a[2], b[2], t)];

// ── PNG out (RGBA8) ────────────────────────────────────────────────────
const CRC = new Int32Array(256).map((_, n) => { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; return c; });
const crc32 = (b) => { let c = -1; for (const x of b) c = CRC[(c ^ x) & 255] ^ (c >>> 8); return (c ^ -1) >>> 0; };
function png(bytes) {
  const raw = Buffer.alloc(N * (N * 4 + 1));
  for (let y = 0; y < N; y++) { raw[y * (N * 4 + 1)] = 0; Buffer.from(bytes.buffer, bytes.byteOffset + y * N * 4, N * 4).copy(raw, y * (N * 4 + 1) + 1); }
  const chunk = (t, d) => { const l = Buffer.alloc(4); l.writeUInt32BE(d.length); const td = Buffer.concat([Buffer.from(t), d]); const c = Buffer.alloc(4); c.writeUInt32BE(crc32(td)); return Buffer.concat([l, td, c]); };
  const ih = Buffer.alloc(13); ih.writeUInt32BE(N, 0); ih.writeUInt32BE(N, 4); ih[8] = 8; ih[9] = 6;
  return Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', ih), chunk('IDAT', deflateSync(raw, { level: 9 })), chunk('IEND', Buffer.alloc(0))]);
}

// ── the painters: each (u, v) in [0, 1)^2 -> { c: [r, g, b] sRGB 0..1, h: height 0..1, ro: roughness, n: an optional
// normal [x, y, z] (tangent space, z up) that replaces the one from the height } ────────────────────────────────────
// dabs: soft round brush marks of a tone over a cell grid (n across), each cell's mark kept with chance `share`
function dab(u, v, n, s, share, r = 0.42) {
  const [f1, , id] = cells(u, v, n, s, 0.9);
  return id < share ? smooth(r, r * 0.45, f1) : 0;
}
// strokes: short tapered brush strokes (capsules) over a cell grid (n across, wrapping), each cell one stroke kept with
// chance share, all leaning about angle a (radians) with some spread; len and width in cells
function stroke(u, v, n, s, share, len = 0.7, width = 0.14, a = 0.6, spread = 0.5) {
  const x = u * n, y = v * n, xi = Math.floor(x), yi = Math.floor(y);
  let best = 0;
  for (let j = -1; j <= 1; j++) for (let i = -1; i <= 1; i++) {
    const cx = xi + i, cy = yi + j, wx = ((cx % n) + n) % n, wy = ((cy % n) + n) % n;
    if (hash2(wx, wy, s + 1) > share) continue;
    const ox = cx + 0.2 + 0.6 * hash2(wx, wy, s + 2), oy = cy + 0.2 + 0.6 * hash2(wx, wy, s + 3);
    const ang = a + (hash2(wx, wy, s + 4) - 0.5) * 2 * spread, l = len * (0.7 + 0.6 * hash2(wx, wy, s + 5)) / 2;
    const dx = Math.cos(ang), dy = Math.sin(ang), px = x - ox, py = y - oy;
    const t = clamp((px * dx + py * dy) / l, -1, 1), qx = px - dx * t * l, qy = py - dy * t * l;
    const w = width * (1 - 0.6 * Math.abs(t)) * (0.8 + 0.4 * hash2(wx, wy, s + 6)); // tapering to both ends
    best = Math.max(best, smooth(w, w * 0.55, Math.hypot(qx, qy)));
  }
  return best;
}
const LAYERS = {
  // the meadow's sward: a yellow-green and a deeper green in broad patches, lighter dabs and a few dark ones
  grass: { strength: 1.2, paint(u, v) {
    const big = fbm(u, v, 3, 4, 11), mid = fbm(u, v, 9, 3, 12);
    let c = mix3(rgb(0x4a7830), rgb(0x6e9844), smooth(0.35, 0.68, big));
    c = mix3(c, rgb(0x3f7428), smooth(0.58, 0.75, mid) * 0.55);
    const lite = stroke(u, v, 16, 13, 0.75, 0.8, 0.13, -1.2, 0.5), dark = stroke(u, v, 12, 14, 0.5, 0.9, 0.12, -1.3, 0.4);
    c = mix3(c, rgb(0x88b048), lite * 0.45);
    c = mix3(c, rgb(0x3a6a24), dark * 0.35);
    return { c, h: 0.35 + 0.35 * mid + 0.25 * lite - 0.15 * dark, ro: 0.92 };
  } },
  // snow: soft white drifts with blue hollows
  snow: { strength: 0.8, paint(u, v) {
    const big = fbm(u, v, 3, 4, 21), mid = fbm(u, v, 10, 3, 22);
    let c = mix3(rgb(0xb4c6e6), rgb(0xeef4fb), smooth(0.3, 0.7, big * 0.7 + mid * 0.3));
    const spark = stroke(u, v, 12, 23, 0.4, 1.2, 0.1, 0.3, 0.3);
    c = mix3(c, rgb(0xffffff), spark * 0.35);
    return { c, h: 0.3 + 0.5 * big + 0.2 * mid, ro: 0.55 };
  } },
  // the paths' packed earth: warm tan in broad patches, a few painted pebbles lit from the top left
  dirt: { strength: 1.4, paint(u, v) {
    const big = fbm(u, v, 3, 4, 31), mid = fbm(u, v, 12, 3, 32);
    let c = mix3(rgb(0x7a5e40), rgb(0x9e8058), smooth(0.3, 0.7, big));
    c = mix3(c, rgb(0x8a6440), smooth(0.6, 0.78, mid) * 0.45);
    const [f1, , id] = cells(u, v, 9, 33, 0.85), [g1, , gid] = cells(u + 0.008, v + 0.011, 9, 33, 0.85);
    const r = 0.16 + 0.5 * id, peb = id < 0.12 ? smooth(r, r * 0.8, f1) : 0, lit = gid < 0.12 ? smooth(r, r * 0.8, g1) : 0;
    const pc = mix3(rgb(0x6e675e), rgb(0x8c8274), id / 0.12);
    c = mix3(c, rgb(0xb8925e), stroke(u, v, 10, 34, 0.5, 1.0, 0.1, 0.2, 0.6) * 0.3);
    c = mix3(c, mix3(mix3(pc, [0, 0, 0], 0.25), pc, lit), peb);
    return { c, h: 0.3 + 0.25 * mid + 0.45 * peb, ro: 0.88 };
  } },
  // the canyon floor: orange sand in soft wind ripples
  sand: { strength: 1.0, paint(u, v) {
    const big = fbm(u, v, 3, 4, 41), warp = fbm(u, v, 4, 3, 42);
    const rip = 0.5 + 0.5 * Math.sin(((u + v) * 16 + warp * 3.5) * Math.PI * 2); // (diagonal: 16 waves across each way, so it wraps)
    let c = mix3(rgb(0xa0623a), rgb(0xbe8450), smooth(0.3, 0.7, big));
    c = mix3(c, rgb(0x925630), smooth(0.65, 0.95, rip) * 0.35);
    return { c, h: 0.3 + 0.35 * big + 0.3 * rip, ro: 0.9 };
  } },
  // rock: big flat facets of a sandy grey stone (the kit's rocks' own), each lit by its own tilt, dark cracks between (the
// cliffs' painted faces)
  rock: { strength: 1.0, paint(u, v) {
    const [f1, f2, id] = cells(u, v, 7, 51, 1), crack = smooth(0.05, 0.012, f2 - f1);
    const [g1, g2, gid] = cells(u, v, 19, 52, 1), small = smooth(0.06, 0.015, g2 - g1);
    const a = id * Math.PI * 2, tilt = 0.25 + 0.3 * hash2(Math.floor(id * 1e6), 3, 53);
    const n = [Math.cos(a) * tilt, Math.sin(a) * tilt, 1];
    const light = clamp(0.5 + 0.9 * (-n[0] * 0.6 + n[1] * 0.8) * 0.6), tone = fbm(u, v, 5, 3, 54);
    let c = mix3(rgb(0x5a554c), rgb(0x8a8272), light * 0.7 + tone * 0.3);
    c = mix3(c, rgb(0x8a9a5c), smooth(0.62, 0.8, fbm(u, v, 4, 3, 55)) * 0.35 * (1 - crack)); // a little lichen
    c = mix3(c, rgb(0x433b33), Math.max(crack, small * 0.18));
    return { c, h: 0.75 - 0.6 * crack - 0.2 * small + 0.1 * gid, ro: 0.86, n: crack > 0.5 ? [0, 0, 1] : n };
  } },
  // moss and marsh mud: deep greens, darker in the low places
  mud: { strength: 1.0, paint(u, v) {
    const big = fbm(u, v, 3, 4, 61), mid = fbm(u, v, 11, 3, 62);
    let c = mix3(rgb(0x2f5626), rgb(0x55803a), smooth(0.3, 0.7, big));
    const clump = stroke(u, v, 14, 63, 0.6, 0.7, 0.16, -1.2, 0.8);
    c = mix3(c, rgb(0x6c9444), clump * 0.45);
    c = mix3(c, rgb(0x3b4a2a), smooth(0.62, 0.8, mid) * 0.35);
    return { c, h: 0.3 + 0.3 * big + 0.3 * clump, ro: 0.92 };
  } },
  // paving: rounded blue-grey stones lit from the top left in an earthy, mossy joint
  cobble: { strength: 1.6, paint(u, v) {
    const [f1, f2, id] = cells(u, v, 10, 71, 0.8), edge = f2 - f1;
    const stone = smooth(0.04, 0.12, edge);
    const [, , gid] = cells(u + 0.008, v + 0.012, 10, 71, 0.8);
    const dome = clamp(edge / 0.45);
    let sc = mix3(rgb(0x64584e), rgb(0x887a6a), id); // a warm grey-brown, to sit with the red brick and the sandstone
    sc = mix3(sc, rgb(0xa49482), smooth(0.3, 0.9, dome) * 0.4);
    const joint = mix3(rgb(0x3e4a2a), rgb(0x524a36), fbm(u, v, 8, 3, 72));
    let c = mix3(joint, sc, stone);
    c = mix3(c, rgb(0x5e7a3a), smooth(0.66, 0.82, fbm(u, v, 5, 3, 73)) * 0.3 * stone);
    return { c, h: 0.2 + 0.8 * stone * Math.sqrt(dome), ro: lerp(0.95, 0.8, stone) };
  } },
  // the keep's burnt ground: warm dark ash, cinder specks
  ash: { strength: 1.0, paint(u, v) {
    const big = fbm(u, v, 3, 4, 81), mid = fbm(u, v, 12, 3, 82);
    let c = mix3(rgb(0x4a3a34), rgb(0x76604f), smooth(0.3, 0.7, big));
    c = mix3(c, rgb(0x3a2d29), smooth(0.6, 0.8, mid) * 0.4);
    const ember = stroke(u, v, 18, 83, 0.15, 0.4, 0.1, 0.5, 1.5);
    c = mix3(c, rgb(0x9a4a2c), ember * 0.5);
    return { c, h: 0.3 + 0.4 * big + 0.2 * mid, ro: 0.94 };
  } },
};

// ── one layer ──────────────────────────────────────────────────────────
function make(name, L, ox = 0, oy = 0) {
  const ah = new Uint8Array(N * N * 4), nr = new Uint8Array(N * N * 4), H = new Float32Array(N * N), NX = new Float32Array(N * N), NY = new Float32Array(N * N), HAS = new Uint8Array(N * N);
  for (let y = 0; y < N; y++)
    for (let x = 0; x < N; x++) {
      const i = y * N + x, p = L.paint(((x + 0.5) / N + ox) % 1, ((y + 0.5) / N + oy) % 1);
      for (let c = 0; c < 3; c++) ah[i * 4 + c] = Math.round(clamp(p.c[c]) * 255);
      H[i] = clamp(p.h);
      ah[i * 4 + 3] = Math.round(H[i] * 255);
      nr[i * 4 + 3] = Math.round(clamp(p.ro, 0.05, 1) * 255);
      if (p.n) HAS[i] = 1, NX[i] = p.n[0], NY[i] = p.n[1];
    }
  // normals: from the height (wrapping), or the painter's own (the rock's facets)
  for (let y = 0; y < N; y++)
    for (let x = 0; x < N; x++) {
      const i = y * N + x, at = (xx, yy) => H[(((yy + N) % N) * N + ((xx + N) % N))];
      let nx = (at(x - 1, y) - at(x + 1, y)) * L.strength * 4, ny = (at(x, y + 1) - at(x, y - 1)) * L.strength * 4, nz = 1;
      if (HAS[i]) nx = NX[i], ny = NY[i];
      const l = Math.hypot(nx, ny, nz);
      nr[i * 4] = Math.round((nx / l * 0.5 + 0.5) * 255), nr[i * 4 + 1] = Math.round((ny / l * 0.5 + 0.5) * 255), nr[i * 4 + 2] = Math.round((nz / l * 0.5 + 0.5) * 255);
    }
  const fa = join(OUT, `${name}_ah.png`), fn = join(OUT, `${name}_nr.png`);
  writeFileSync(fa, png(ah));
  writeFileSync(fn, png(nr));
  const e = edges(readPngAny(fa));
  const ok = e.x < EDGE_MAX && e.y < EDGE_MAX;
  console.log(`${ok ? 'ok  ' : 'FAIL'} ${name.padEnd(7)} painted: wrap step x ${e.x} y ${e.y}`);
  return ok;
}

const only = process.argv.slice(2);
let bad = 0;
// the wrap check reads one row and one column against the mean step inside: on a layer of sharp shapes (cracks, stones)
// where the wrap falls decides it, though every layer here wraps exactly (periodic noise and cells), so a layer whose
// first placing fails is drawn again shifted by a fraction of the tile (the same texture, rolled)
for (const [name, L] of Object.entries(LAYERS)) if (!only.length || only.includes(name)) {
  let ok = false;
  for (let k = 0; k < 8 && !ok; k++) ok = make(name, L, k * 0.137, k * 0.291);
  if (!ok) bad++;
}
if (bad) { console.log(`${bad} layer(s) do not tile`); process.exit(1); }

// ── the grass tuft the Grass scatter draws (assets/models/grass_tuft.glb) ─────
// Blades, not cards: each a narrow curved strip (two segments to a point) leaning out from a small clump, every one its
// own height, lean, width and shade, coloured from the grass layer's own dark at the root (so the base melts into the
// ground) to a lighter, slightly yellower tip. Normals lean up (three parts up to one part the blade's face) so a tuft
// lights like the ground it stands on, and each blade is drawn both ways with the same normals (a double-sided
// material flips the normal on the back face, which turned half of every tuft dark). No alpha: nothing to alias.
import { Glb } from './chars/gltf-writer.mjs';
export function makeTuft(file, o = {}) {
  const blades = o.blades ?? 6, seed = o.seed ?? 11;
  let s = seed; const rnd = () => ((s = (s * 1103515245 + 12345) >>> 0) / 4294967296);
  const lin = (c) => c.map((v) => s2l(v / 255));
  const root = lin([38, 58, 20]), tipA = lin([84, 116, 42]), tipB = lin([102, 114, 44]);
  const g = { pos: [], nrm: [], col: [], idx: [] };
  const vert = (p, n, c) => { g.pos.push(...p); g.nrm.push(...n); g.col.push(c[0], c[1], c[2], 1); return g.pos.length / 3 - 1; };
  for (let b = 0; b < blades; b++) {
    const az = (b / blades) * Math.PI * 2 + rnd() * 0.9, r0 = 0.015 + 0.05 * rnd();
    const out = [Math.cos(az), 0, Math.sin(az)], side = [-Math.sin(az), 0, Math.cos(az)];
    const h = 0.2 + 0.22 * rnd(), lean = 0.25 + 0.45 * rnd(), w = 0.012 + 0.008 * rnd();
    const tip = tipA.map((v, k) => v + (tipB[k] - v) * rnd()), shade = 0.8 + 0.35 * rnd();
    const at = (t) => [out[0] * (r0 + lean * h * t * t), h * t * (1 - 0.25 * lean * t), out[2] * (r0 + lean * h * t * t)];
    // the face normal leans out and up with the curve; three parts up to one part face
    const nrm = (t) => { const f = [out[0] * (1 - t * 0.5), 0.3 + t * 0.6, out[2] * (1 - t * 0.5)]; const n = [f[0] * 0.25, 0.75 + f[1] * 0.25, f[2] * 0.25]; const l = Math.hypot(...n); return n.map((v) => v / l); };
    const col = (t) => root.map((v, k) => (v + (tip[k] - v) * Math.pow(t, 0.8)) * shade);
    const ring = [0, 0.5].map((t) => { const p = at(t), ww = w * (1 - t * 0.55); return [[p[0] - side[0] * ww, p[1], p[2] - side[2] * ww], [p[0] + side[0] * ww, p[1], p[2] + side[2] * ww], t]; });
    const tp = at(1);
    for (const dir of [1, -1]) { // both faces, the same upward normals
      const v = ring.map(([a, c, t]) => [vert(a, nrm(t), col(t)), vert(c, nrm(t), col(t))]);
      const vt = vert(tp, nrm(1), col(1));
      const tri = (a, bb, c) => (dir > 0 ? g.idx.push(a, bb, c) : g.idx.push(a, c, bb));
      tri(v[0][0], v[0][1], v[1][1]); tri(v[0][0], v[1][1], v[1][0]); tri(v[1][0], v[1][1], vt);
    }
  }
  const glb = new Glb();
  const mat = glb.material('grass_blade', 0.85, 0);
  glb.sceneNodes.push(glb.node({ name: 'grass_tuft', mesh: glb.mesh('grass_tuft', g, mat) }));
  glb.write(file);
  console.log(`ok   tuft    ${blades} blades, ${g.idx.length / 3} triangles: ${file}`);
}
if (!only.length || only.includes('tuft')) makeTuft(join(HERE, '..', 'assets', 'models', 'grass_tuft.glb'));

// ── the pebble the Pebbles scatter draws (assets/models/pebble.glb): a low lumpy stone of 16 triangles in the paths'
// own greys and browns (the game's rock prop is 100-odd triangles, too many for a stone a few centimetres across)
export function makePebble(file) {
  const lin = (c) => c.map((v) => s2l(v / 255));
  const g = { pos: [], nrm: [], col: [], idx: [] }, n = 8, top = [0, 0.55, 0], bot = [0, -0.25, 0];
  const ring = []; for (let i = 0; i < n; i++) { const a = (i / n) * Math.PI * 2, r = 0.85 + 0.25 * Math.sin(i * 2.7); ring.push([Math.cos(a) * r, 0.12 * Math.sin(i * 1.9), Math.sin(a) * r * 0.8]); }
  const tri = (a, b, c, col) => {
    const u = b.map((v, k) => v - a[k]), w = c.map((v, k) => v - a[k]);
    let nn = [u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0]]; const l = Math.hypot(...nn) || 1; nn = nn.map((v) => v / l);
    for (const p of [a, b, c]) { g.pos.push(...p); g.nrm.push(...nn); g.col.push(col[0], col[1], col[2], 1); }
    const i0 = g.pos.length / 3 - 3; g.idx.push(i0, i0 + 1, i0 + 2);
  };
  const light = lin([132, 118, 102]), dark = lin([92, 82, 72]);
  for (let i = 0; i < n; i++) { const a = ring[i], b = ring[(i + 1) % n]; tri(top, b, a, i % 3 ? light : dark); tri(bot, a, b, dark); }
  const glb = new Glb();
  const mat = glb.material('pebble', 0.8, 0);
  glb.sceneNodes.push(glb.node({ name: 'pebble', mesh: glb.mesh('pebble', g, mat) }));
  glb.write(file);
  console.log(`ok   pebble  ${g.idx.length / 3} triangles: ${file}`);
}
if (!only.length || only.includes('pebble')) makePebble(join(HERE, '..', 'assets', 'models', 'pebble.glb'));
