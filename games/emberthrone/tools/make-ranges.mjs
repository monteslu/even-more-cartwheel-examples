// Distant mountain relief in linear light. U wraps around the range,
// V follows height above the foot. Regenerate with node tools/make-ranges.mjs.
import { fileURLToPath } from 'node:url';
import { fbm, smooth, clamp, save } from './chars/texlib.mjs';

const W = 1024, H = 256;
const height = new Float32Array(W * H);
const pixels = new Uint8Array(W * H * 3);
for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
  const u = x / W, v = y / H;
  const warp = fbm(u, v * .38, 7, 5, 751) - .5;
  const s = u + .087 * warp + .059 * v;
  const t = v * .16 + .024 * warp;
  const ridge = 1 - Math.abs(2 * fbm(s, t, 18, 6, 752) - 1);
  const ribs = 1 - Math.abs(2 * fbm(s - v * .106, t, 42, 5, 753) - 1);
  height[y * W + x] = ridge + .53 * ribs + .18 * fbm(u, v * .25, 127, 3, 754);
}
for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
  const i = y * W + x;
  const at = dx => height[y * W + ((x + dx + W) % W)];
  const slope = at(1) - at(-1) + .34 * (at(5) - at(-5));
  const face = smooth(-.14, .19, slope);
  const chute = smooth(1, 1.47, height[i]);
  const ice = clamp(.14 + .39 * face + .58 * chute);
  const k = 1 - smooth(.17, .55, y / H);
  pixels[3*i] = Math.round(255 * (1 - k * (1 - ice)));
  pixels[3*i+1] = Math.round(255 * (1 - .89 * k * (1 - ice)));
  pixels[3*i+2] = Math.round(255 * (1 - .69 * k * (1 - ice)));
}
save(fileURLToPath(new URL('../assets/textures/ranges.png', import.meta.url)), W, H, 3, pixels);
