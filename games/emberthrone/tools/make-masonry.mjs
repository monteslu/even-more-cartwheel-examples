// The building materials world.c builds walls, stairs, roofs, gates and doors from, from CC0 photo-scanned PBR sets
// (Poly Haven, CC0; see CREDITS), graded to the game's palette and written as the sets world.c loads:
// assets/textures/<set>_c.png (colour, sRGB), _n.png (normal, +Y / OpenGL), _orm.png (occlusion in red, roughness in
// green, metalness 0 in blue), 1024 square.
//
// Per set: the scan's colour times a share of its ambient occlusion (the mortar joints and the gaps between stones read
// deeper); its tile-sized light and dark patches taken partly out (a blotch the size of the tile comes round every
// repeat along a wall and shows as a pattern); then graded so its mean colour, saturation and contrast are the set's own;
// its normal deepened a little so the courses catch the low sun; its roughness kept about the set's mean. Every step
// wraps at the edges and the result is checked to tile (the luma step across the wrap against the step between
// neighbours inside, as make-ground.mjs checks the terrain's layers).
//
// The sources are fetched once into out/masonry-src (not committed; out/ is ignored). Run:
//   node games/emberthrone/tools/make-masonry.mjs [set ...]
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { mkdirSync, writeFileSync, readFileSync, existsSync } from 'node:fs';
import { deflateSync } from 'node:zlib';
import { readPngAny, edges, EDGE_MAX } from '../../../tests/emberthrone-ground.mjs';

const HERE = dirname(fileURLToPath(import.meta.url));
const ROOT = join(HERE, '..', '..', '..');
const OUT = join(HERE, '..', 'assets', 'textures');
const SRC = join(ROOT, 'out', 'masonry-src');
mkdirSync(SRC, { recursive: true });
const N = 1024;
// the wrap check's bar: the ground's (EDGE_MAX) half as much again, as a mortar joint that falls on the wrap is a step
// the ground never has (each set was also looked at tiled 2 x 2)
const WRAP_MAX = EDGE_MAX * 1.65;

// each set: its Poly Haven source and its grade (mean colour in sRGB 0..255, saturation, contrast about the mean, how
// much of the tile-sized patches to take out, how much the occlusion darkens, the normal's depth, the mean roughness)
export const SETS = {
  // the hollow's ruins, the stairs and the buttresses: weathered grey-buff rubble in courses, deep joints
  stone: { ph: 'castle_wall_slates', mean: [122, 116, 104], sat: 0.85, contrast: 1.12, flat: 0.45, ao: 0.75, nrm: 1.4, ro: 0.86 },
  // the keep: dressed blocks of a dusky red sandstone, worn at the arrises
  stone_red: { ph: 'medieval_blocks_05', mean: [112, 82, 70], sat: 0.6, contrast: 1.15, flat: 0.45, ao: 0.75, nrm: 1.4, ro: 0.84 },
  // the Tidecaller's temple: pale weathered ashlar, big blocks
  marble: { ph: 'white_sandstone_blocks_02', mean: [182, 184, 176], sat: 0.5, contrast: 1.1, flat: 0.5, ao: 0.6, nrm: 1.2, ro: 0.72 },
  // flagstones: wall copings, the paving slabs the world builds, the lever's plinth
  flag: { ph: 'grey_stone_path', mean: [118, 114, 106], sat: 0.8, contrast: 1.1, flat: 0.5, ao: 0.7, nrm: 1.3, ro: 0.84 },
  // doors, timbers, the shields: old split planks
  wood: { ph: 'old_planks_02', mean: [96, 70, 48], sat: 0.95, contrast: 1.15, flat: 0.4, ao: 0.6, nrm: 1.2, ro: 0.8 },
  // the roofs: split slates, blue-grey
  slate: { ph: 'roof_slates_02', mean: [70, 74, 84], sat: 0.8, contrast: 1.2, flat: 0.4, ao: 0.7, nrm: 1.4, ro: 0.7 },
};

async function get(url, file) {
  if (existsSync(file)) return readFileSync(file);
  const r = await fetch(url, { redirect: 'follow' });
  if (!r.ok) throw new Error(`${url}: HTTP ${r.status}`);
  const b = Buffer.from(await r.arrayBuffer());
  writeFileSync(file, b);
  return b;
}
async function fetchSet(L) {
  const dir = join(SRC, L.ph);
  mkdirSync(dir, { recursive: true });
  const maps = {};
  const base = `https://dl.polyhaven.org/file/ph-assets/Textures/png/1k/${L.ph}/${L.ph}`;
  for (const [k, s] of Object.entries({ color: 'diff', normal: 'nor_gl', rough: 'rough', ao: 'ao' })) {
    maps[k] = join(dir, `${s}.png`);
    try { await get(`${base}_${s}_1k.png`, maps[k]); } catch (e) { if (k === 'ao') { maps[k] = null; continue; } throw e; }
  }
  return maps;
}

const s2l = (c) => (c <= 0.04045 ? c / 12.92 : Math.pow((c + 0.055) / 1.055, 2.4));
const l2s = (c) => { c = Math.min(1, Math.max(0, c)); return c <= 0.0031308 ? c * 12.92 : 1.055 * Math.pow(c, 1 / 2.4) - 0.055; };
function planes(file) {
  const im = readPngAny(file), out = [];
  for (let c = 0; c < im.ch; c++) {
    const p = new Float32Array(N * N);
    for (let y = 0; y < N; y++) for (let x = 0; x < N; x++) {
      const fx = (x + 0.5) * im.w / N - 0.5, fy = (y + 0.5) * im.h / N - 0.5, x0 = Math.floor(fx), y0 = Math.floor(fy), u = fx - x0, v = fy - y0;
      const at = (xx, yy) => im.px[((((yy % im.h) + im.h) % im.h) * im.w + (((xx % im.w) + im.w) % im.w)) * im.ch + c] / 255;
      p[y * N + x] = (at(x0, y0) * (1 - u) + at(x0 + 1, y0) * u) * (1 - v) + (at(x0, y0 + 1) * (1 - u) + at(x0 + 1, y0 + 1) * u) * v;
    }
    out.push(p);
  }
  return out;
}
function blur(p, r) {
  let a = Float32Array.from(p), b = new Float32Array(N * N);
  const k = 1 / (2 * r + 1);
  for (let pass = 0; pass < 3; pass++) {
    for (let y = 0; y < N; y++) { let s = 0; for (let i = -r; i <= r; i++) s += a[y * N + ((i + N) % N)]; for (let x = 0; x < N; x++) { b[y * N + x] = s * k; s += a[y * N + ((x + r + 1) % N)] - a[y * N + ((x - r + N) % N)]; } }
    for (let x = 0; x < N; x++) { let s = 0; for (let i = -r; i <= r; i++) s += b[((i + N) % N) * N + x]; for (let y = 0; y < N; y++) { a[y * N + x] = s * k; s += b[((y + r + 1) % N) * N + x] - b[((y - r + N) % N) * N + x]; } }
  }
  return a;
}
const mean = (p) => { let s = 0; for (const v of p) s += v; return s / p.length; };

const CRC = new Int32Array(256).map((_, n) => { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; return c; });
const crc32 = (b) => { let c = -1; for (const x of b) c = CRC[(c ^ x) & 255] ^ (c >>> 8); return (c ^ -1) >>> 0; };
function png(bytes, ch) {
  const raw = Buffer.alloc(N * (N * ch + 1));
  for (let y = 0; y < N; y++) { raw[y * (N * ch + 1)] = 0; Buffer.from(bytes.buffer, bytes.byteOffset + y * N * ch, N * ch).copy(raw, y * (N * ch + 1) + 1); }
  const chunk = (t, d) => { const l = Buffer.alloc(4); l.writeUInt32BE(d.length); const td = Buffer.concat([Buffer.from(t), d]); const c = Buffer.alloc(4); c.writeUInt32BE(crc32(td)); return Buffer.concat([l, td, c]); };
  const ih = Buffer.alloc(13); ih.writeUInt32BE(N, 0); ih.writeUInt32BE(N, 4); ih[8] = 8; ih[9] = ch === 4 ? 6 : 2;
  return Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', ih), chunk('IDAT', deflateSync(raw, { level: 9 })), chunk('IEND', Buffer.alloc(0))]);
}

async function make(name, L) {
  const m = await fetchSet(L);
  const col = planes(m.color).slice(0, 3).map((p) => p.map(s2l));
  const ao = m.ao ? planes(m.ao)[0] : null, nrm = planes(m.normal), rough = planes(m.rough)[0];
  if (ao) for (let i = 0; i < N * N; i++) { const k = 1 - L.ao * (1 - ao[i]); for (const c of col) c[i] *= k; }
  const lum = new Float32Array(N * N);
  for (let i = 0; i < N * N; i++) lum[i] = 0.2126 * col[0][i] + 0.7152 * col[1][i] + 0.0722 * col[2][i];
  const wide = blur(lum, 120), lm = mean(lum);
  for (let i = 0; i < N * N; i++) { const k = Math.pow(lm / Math.max(wide[i], 1e-4), L.flat); for (const c of col) c[i] *= k; }
  const S = col.map((p) => p.map(l2s));
  const mu = S.map(mean), ml = 0.2126 * mu[0] + 0.7152 * mu[1] + 0.0722 * mu[2];
  for (let i = 0; i < N * N; i++) {
    const l = 0.2126 * S[0][i] + 0.7152 * S[1][i] + 0.0722 * S[2][i], l2 = ml + (l - ml) * L.contrast;
    for (let c = 0; c < 3; c++) S[c][i] = l2 + (S[c][i] - l) * L.sat;
  }
  const mu2 = S.map(mean), target = L.mean.map((v) => v / 255);
  for (let c = 0; c < 3; c++) { const g = s2l(target[c]) / Math.max(s2l(mu2[c]), 1e-4); for (let i = 0; i < N * N; i++) S[c][i] = l2s(s2l(Math.max(0, S[c][i])) * g); }
  const rm = mean(rough);
  const c3 = new Uint8Array(N * N * 3), n3 = new Uint8Array(N * N * 3), o3 = new Uint8Array(N * N * 3);
  for (let i = 0; i < N * N; i++) {
    for (let c = 0; c < 3; c++) c3[i * 3 + c] = Math.round(Math.min(1, Math.max(0, S[c][i])) * 255);
    let x = (nrm[0][i] * 2 - 1) * L.nrm, y = (nrm[1][i] * 2 - 1) * L.nrm, z = nrm[2][i] * 2 - 1;
    const l = Math.hypot(x, y, z) || 1;
    n3[i * 3] = Math.round((x / l * 0.5 + 0.5) * 255), n3[i * 3 + 1] = Math.round((y / l * 0.5 + 0.5) * 255), n3[i * 3 + 2] = Math.round((z / l * 0.5 + 0.5) * 255);
    o3[i * 3] = Math.round((ao ? 0.35 + 0.65 * ao[i] : 1) * 255); /* (the colour already carries most of it: the map adds the rest under ambient light) */
    o3[i * 3 + 1] = Math.round(Math.min(1, Math.max(0.05, L.ro + (rough[i] - rm) * 0.6)) * 255);
    o3[i * 3 + 2] = 0;
  }
  const fc = join(OUT, `${name}_c.png`);
  writeFileSync(fc, png(c3, 3));
  writeFileSync(join(OUT, `${name}_n.png`), png(n3, 3));
  writeFileSync(join(OUT, `${name}_orm.png`), png(o3, 3));
  const e = edges(readPngAny(fc));
  const ok = e.x < WRAP_MAX && e.y < WRAP_MAX;
  console.log(`${ok ? 'ok  ' : 'FAIL'} ${name.padEnd(9)} Poly Haven ${L.ph}: wrap step x ${e.x} y ${e.y}`);
  return ok;
}

const only = process.argv.slice(2);
let bad = 0;
for (const [name, L] of Object.entries(SETS)) if (!only.length || only.includes(name)) if (!(await make(name, L))) bad++;
if (bad) { console.log(`${bad} set(s) do not tile`); process.exit(1); }
