#!/usr/bin/env node
// make-clouds.mjs: the sky's cloud deck (assets/textures/clouds_c.png), drawn on the dome round the camera (world.c
// build_sky). A tileable sheet of cumulus and stratocumulus from noise, no painting: billowing density (domain-warped
// fractal noise, the warp folding it into cauliflower heads), a soft feathered edge, wisps between the heads; each texel
// lit by how much cloud lies between it and the low sun (a short march through the density toward the sun: thin sun
// edges glow warm, thick cores and the side away from the sun go a cool blue grey) plus a little sky light, so the
// heads read as volumes against the sky. Alpha is the cloud. Run:
//   node games/emberthrone/tools/make-clouds.mjs
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { fbm, smooth, clamp, save } from './chars/texlib.mjs';

const HERE = dirname(fileURLToPath(import.meta.url));
const N = 1024;
// the sun's direction across the sheet (the deck's uv; world.c maps x and z onto u and v) and its colour on thin cloud
const SUN = [0.62, -0.78], LIT = [1.0, 0.93, 0.82], SHADE = [0.58, 0.62, 0.72], SKY = [0.62, 0.72, 0.86];
const D = new Float32Array(N * N);
for (let y = 0; y < N; y++) for (let x = 0; x < N; x++) {
  const u = x / N, v = y / N;
  // warp: the coordinates pushed by a coarser noise, so the heads bulge and fold
  const wu = u + 0.13 * (fbm(u, v, 3, 4, 11) - 0.5), wv = v + 0.13 * (fbm(u, v, 3, 4, 12) - 0.5);
  const base = fbm(wu, wv, 5, 7, 21); // the clouds' layout and their billows
  const cover = fbm(u, v, 2, 3, 31); // where the sky is open and where it is broken cloud
  const billow = 1 - Math.abs(2 * fbm(wu, wv, 16, 4, 41) - 1); // cauliflower detail on the heads
  const d = (base - 0.485 + 0.42 * (cover - 0.5)) * 3.1 + 0.31 * (billow - 0.68);
  D[y * N + x] = clamp(d);
}
const at = (x, y) => D[(((y % N) + N) % N) * N + (((x % N) + N) % N)];
const px = new Uint8Array(N * N * 4);
for (let y = 0; y < N; y++) for (let x = 0; x < N; x++) {
  const d = D[y * N + x];
  const a = smooth(0.0, 0.62, d);
  // optical depth toward the sun: a few samples along the sun's direction
  let od = 0;
  for (let k = 1; k <= 8; k++) od += at(Math.round(x + SUN[0] * k * 3), Math.round(y + SUN[1] * k * 3));
  const sunlit = Math.exp(-od * 0.3), thick = smooth(0.3, 1, d);
  const c = [0, 1, 2].map((i) => {
    const k = Math.pow(sunlit, 0.7) * (1 - 0.25 * thick);
    return clamp(SHADE[i] + (LIT[i] * 1.08 - SHADE[i]) * k + 0.1 * SKY[i]);
  });
  const o = (y * N + x) * 4;
  px[o] = Math.round(255 * c[0]), px[o + 1] = Math.round(255 * c[1]), px[o + 2] = Math.round(255 * c[2]), px[o + 3] = Math.round(255 * a * 0.97);
}
const out = join(HERE, '..', 'assets', 'textures', 'clouds_c.png');
save(out, N, N, 4, px);
console.log('clouds:', out);
