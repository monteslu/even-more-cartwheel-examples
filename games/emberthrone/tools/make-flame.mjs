// The braziers' flame: one tongue of fire over its life as a flipbook (8 x 8 frames of 128 x 128, row 0 at the top, the
// GPUParticles3D hframes / vframes order), straight RGBA. A tongue is born small at the bowl, swells to its full height
// as its edges lick sideways on rising noise, then lets go of the bowl and thins away upward. The game emits a few at
// once, evenly staggered, so the fire as a whole keeps one brightness while each tongue swells and fades (no flicker).
// Everything is computed here (no source images). Run:
//   node games/emberthrone/tools/make-flame.mjs
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { mkdirSync, writeFileSync } from 'node:fs';
import { deflateSync } from 'node:zlib';

const HERE = dirname(fileURLToPath(import.meta.url));
const OUT = join(HERE, '..', 'assets', 'textures', 'fx');
mkdirSync(OUT, { recursive: true });
const G = 8, F = 128, W = G * F;

const hash = (x, y, s) => { let h = (Math.imul(x, 374761393) + Math.imul(y, 668265263) + Math.imul(s, 2246822519)) | 0; h = Math.imul(h ^ (h >>> 13), 1274126177); return ((h ^ (h >>> 16)) >>> 0) / 4294967296; };
const sm = (t) => t * t * (3 - 2 * t);
function vnoise(x, y, s) {
  const xi = Math.floor(x), yi = Math.floor(y), fx = sm(x - xi), fy = sm(y - yi);
  const a = hash(xi, yi, s), b = hash(xi + 1, yi, s), c = hash(xi, yi + 1, s), d = hash(xi + 1, yi + 1, s);
  return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}
const fbm = (x, y, s, oct = 4) => { let v = 0, a = 0.5, f = 1; for (let i = 0; i < oct; i++) { v += a * vnoise(x * f, y * f, s + i); f *= 2.07; a *= 0.5; } return v / 0.9375; };
const clamp = (v, a = 0, b = 1) => Math.min(b, Math.max(a, v));
const smooth = (e0, e1, x) => sm(clamp((x - e0) / (e1 - e0)));
const ramp = [[0, [0.5, 0.06, 0.01]], [0.35, [0.95, 0.32, 0.05]], [0.65, [1, 0.62, 0.16]], [0.85, [1, 0.86, 0.48]], [1, [1, 0.97, 0.85]]];
const rampAt = (t) => { for (let i = 1; i < ramp.length; i++) if (t <= ramp[i][0]) { const [t0, c0] = ramp[i - 1], [t1, c1] = ramp[i], k = (t - t0) / (t1 - t0); return c0.map((v, j) => v + (c1[j] - v) * k); } return ramp[ramp.length - 1][1]; };

const px = new Uint8Array(W * W * 4);
for (let f = 0; f < G * G; f++) {
  const u = f / (G * G - 1), ox = (f % G) * F, oy = Math.floor(f / G) * F;
  const base = 0.9 - 0.42 * smooth(0.5, 1, u);                 /* the tongue lets go of the bowl late in its life */
  const top = 0.9 - (0.3 + 0.52 * smooth(0, 0.45, u)) - 0.1 * u; /* and grows to its height early */
  const life = smooth(0, 0.12, u) * (1 - smooth(0.72, 1, u));
  for (let y = 0; y < F; y++) for (let x = 0; x < F; x++) {
    const qx = (x + 0.5) / F, qy = (y + 0.5) / F;
    const t = (0.9 - qy) / Math.max(0.9 - top, 1e-3); /* 0 at the bowl, 1 at the tip */
    let d = 0;
    if (qy < base + 0.06 && t < 1.15) {
      const sway = (fbm(qy * 3.2 + u * 2.6, 3.1, 7) - 0.5) * 0.16 * t;
      const lick = (fbm(qx * 7 + 11, qy * 6 + u * 5.5, 13) - 0.5);
      const half = 0.27 * Math.pow(clamp(1 - t), 0.7) * (0.75 + 0.5 * smooth(-0.1, 0.25, t));
      const e = 1 - Math.abs(qx - 0.5 - sway) / Math.max(half + lick * 0.13, 1e-3);
      d = clamp(e * 1.15 + lick * 1.1) * (1 - smooth(0.85, 1.15, t + lick * 0.3)) * smooth(base + 0.06, base - 0.06, qy);
    }
    d *= life;
    const edge = smooth(0, 0.06, Math.min(qx, 1 - qx, qy, 1 - qy));
    d *= edge;
    const c = rampAt(clamp(d * 0.95 - t * 0.5 + 0.12));
    const i = ((oy + y) * W + ox + x) * 4;
    px[i] = Math.round(c[0] * 255), px[i + 1] = Math.round(c[1] * 255), px[i + 2] = Math.round(c[2] * 255), px[i + 3] = Math.round(clamp(d) * 255);
  }
}
const CRC = new Int32Array(256).map((_, n) => { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; return c; });
const crc32 = (b) => { let c = -1; for (const x of b) c = CRC[(c ^ x) & 255] ^ (c >>> 8); return (c ^ -1) >>> 0; };
const raw = Buffer.alloc(W * (W * 4 + 1));
for (let y = 0; y < W; y++) { raw[y * (W * 4 + 1)] = 0; Buffer.from(px.buffer, y * W * 4, W * 4).copy(raw, y * (W * 4 + 1) + 1); }
const chunk = (t, d) => { const l = Buffer.alloc(4); l.writeUInt32BE(d.length); const td = Buffer.concat([Buffer.from(t), d]); const c = Buffer.alloc(4); c.writeUInt32BE(crc32(td)); return Buffer.concat([l, td, c]); };
const ih = Buffer.alloc(13); ih.writeUInt32BE(W, 0); ih.writeUInt32BE(W, 4); ih[8] = 8; ih[9] = 6;
writeFileSync(join(OUT, 'flame.png'), Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', ih), chunk('IDAT', deflateSync(raw, { level: 9 })), chunk('IEND', Buffer.alloc(0))]));
console.log('flame.png: 8 x 8 frames of 128');
