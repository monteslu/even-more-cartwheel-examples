// The sky behind the crack, as Erosion's createSky() draws it into its cube (three's SkyMesh with his settings,
// tinted to a clear sky's colour; sky-cpu.js), as six faces of 128 texels in GL's cube layout (face order +x -x +y
// -y +z -z, row 0 at t = 0), RGBA floats. The cart multiplies it by the sky's scale (his backgroundIntensity).
//   node games/narrowline/tools/erosion/build-sky.mjs [out.bin]
import { writeFileSync } from 'node:fs';
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { createSky } from './sky-cpu.js';

const HERE = dirname(fileURLToPath(import.meta.url));
const out = resolve(process.argv[2] ?? resolve(HERE, '../../assets/sky.bin'));
const N = 128, sky = createSky(), data = new Float32Array(6 * N * N * 4);
const dir = (f, sc, tc) => [[1, -tc, -sc], [-1, -tc, sc], [sc, 1, tc], [sc, -1, -tc], [sc, -tc, 1], [-sc, -tc, -1]][f];
for (let f = 0; f < 6; f++) for (let j = 0; j < N; j++) for (let i = 0; i < N; i++) {
  const d = dir(f, (i + .5) / N * 2 - 1, (j + .5) / N * 2 - 1), l = Math.hypot(...d), L = sky.radiance(d[0] / l, d[1] / l, d[2] / l);
  data.set([L[0], L[1], L[2], 1], ((f * N + j) * N + i) * 4);
}
writeFileSync(out, Buffer.concat([Buffer.from(Uint32Array.from([N]).buffer), Buffer.from(data.buffer)]));
console.log(`wrote ${out}: ${N} texels a face, scale ${sky.scale.toFixed(1)}`);
