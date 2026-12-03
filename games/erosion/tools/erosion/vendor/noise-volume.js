import { randomSeed } from './noise.js';

// Perlin noise kept in a small 3D texture, four fields of it, repeating every
// CELLS cells: a sample costs a texture read where the noise itself, worked
// out, costs a few hundred operations, and one read gives four. (The same
// noise as TSL's mx_noise_float: its gradients, its ease and its range. Its
// texels are an eighth of a cell, so between them the filtering is within two
// or three hundredths of the noise: for the rock's broad patches, not for
// what is drawn as lines.)
const CELLS = 8, TEXELS = 64, RANGE = .982;

function field(random, out, channel) {
  const gradients = new Float32Array(CELLS ** 3 * 3);
  // The twelve edges of a cube, four of them twice, as the reference noise has it.
  const EDGES = [[1, 1, 0], [-1, 1, 0], [1, -1, 0], [-1, -1, 0], [1, 0, 1], [-1, 0, 1], [1, 0, -1], [-1, 0, -1], [0, 1, 1], [0, -1, 1], [0, 1, -1], [0, -1, -1], [1, 1, 0], [0, -1, 1], [-1, 1, 0], [0, -1, -1]];
  for (let i = 0; i < CELLS ** 3; i++) gradients.set(EDGES[Math.floor(random() * 16)], i * 3);
  const per = TEXELS / CELLS, at = new Float32Array(per), ease = new Float32Array(per);
  for (let i = 0; i < per; i++) { const f = at[i] = (i + .5) / per; ease[i] = f * f * f * (f * (f * 6 - 15) + 10); }
  const gx = new Float32Array(8), gy = new Float32Array(8), gz = new Float32Array(8), part = new Float32Array(8);
  const g = (x, y, z) => (((z % CELLS) * CELLS + y % CELLS) * CELLS + x % CELLS) * 3;
  for (let cz = 0; cz < CELLS; cz++) for (let cy = 0; cy < CELLS; cy++) for (let cx = 0; cx < CELLS; cx++) {
    const c = [g(cx, cy, cz), g(cx + 1, cy, cz), g(cx, cy + 1, cz), g(cx + 1, cy + 1, cz), g(cx, cy, cz + 1), g(cx + 1, cy, cz + 1), g(cx, cy + 1, cz + 1), g(cx + 1, cy + 1, cz + 1)];
    for (let n = 0; n < 8; n++) { gx[n] = gradients[c[n]]; gy[n] = gradients[c[n] + 1]; gz[n] = gradients[c[n] + 2]; }
    for (let k = 0; k < per; k++) for (let j = 0; j < per; j++) {
      // Along a row of texels each corner's part is linear in x.
      const y = at[j], z = at[k], v = ease[j], w = ease[k], row = (((cz * per + k) * TEXELS + cy * per + j) * TEXELS + cx * per) * 4 + channel;
      for (let n = 0; n < 8; n++) part[n] = gy[n] * (n & 2 ? y - 1 : y) + gz[n] * (n & 4 ? z - 1 : z) - (n & 1 ? gx[n] : 0);
      const v0 = 1 - v, w0 = 1 - w, a = v0 * w0, b = v * w0, e = v0 * w, f = v * w;
      const p0 = part[0] * a + part[2] * b + part[4] * e + part[6] * f, s0 = gx[0] * a + gx[2] * b + gx[4] * e + gx[6] * f;
      const p1 = part[1] * a + part[3] * b + part[5] * e + part[7] * f, s1 = gx[1] * a + gx[3] * b + gx[5] * e + gx[7] * f;
      for (let i = 0; i < per; i++) { const x = at[i], left = p0 + s0 * x, right = p1 + s1 * x; out[row + i * 4] = (left + (right - left) * ease[i]) * RANGE; }
    }
  }
}

// Four fields at a point (in cells), in the components of a vec4.
// (The values are all within ±1; DataUtils.toHalfFloat() clamps, and warns, and
// took a third of a second over the million of them.)
const bits = new Float32Array(1), word = new Uint32Array(bits.buffer);
function toHalf(value) {
  bits[0] = value;
  const w = word[0], sign = w >>> 16 & 0x8000, exponent = (w >>> 23 & 255) - 112;
  return exponent <= 0 ? sign : sign | exponent << 10 | w >>> 13 & 1023;
}
export const VOLUME = { CELLS, TEXELS, field, toHalf };
