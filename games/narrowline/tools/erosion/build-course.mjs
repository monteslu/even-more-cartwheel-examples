// Narrowline's courses: canyons of our own, each grown by mrdoob's Erosion code (MIT, vendor/LICENSE) from a seed of
// ours. His files stay as they are: for a course, the tools are copied to tools/erosion/out/course-<seed>/ and the
// copy's canyon.js given the course's seed (its noise, which carves the walls, the depth, the openings and the
// beams, and the phases and sizes of the harmonics that lay out its loop in plan); build-canyon.mjs then runs there
// and its packed asset is written to games/narrowline/assets/course-<seed>.bin. About five minutes a course.
//   node games/narrowline/tools/erosion/build-course.mjs <seed> [<seed> ...] [--threads N]
import { cpSync, mkdirSync, readFileSync, rmSync, symlinkSync, writeFileSync, existsSync, readdirSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { spawnSync } from 'node:child_process';

const HERE = dirname(fileURLToPath(import.meta.url));
const args = process.argv.slice(2), seeds = args.filter((a, i) => /^\d+$/.test(a) && args[i - 1] !== '--threads').map(Number);
const ti = args.indexOf('--threads'), threads = ti >= 0 ? ['--threads', args[ti + 1]] : [];
const checkOnly = args.includes('--check');
if (!seeds.length) { console.error('usage: build-course.mjs <seed> [<seed> ...]'); process.exit(2); }

// a seed's own random numbers (mulberry32)
function rng(seed) {
  let s = seed >>> 0;
  return () => { s += 0x6d2b79f5; let t = Math.imul(s ^ s >>> 15, 1 | s); t ^= t + Math.imul(t ^ t >>> 7, 61 | t); return ((t ^ t >>> 14) >>> 0) / 4294967296; };
}

for (const seed of seeds) {
  const dir = join(HERE, 'out', `course-${seed}`);
  rmSync(dir, { recursive: true, force: true });
  mkdirSync(dir, { recursive: true });
  for (const f of readdirSync(HERE)) if (/\.(m?js)$/.test(f)) cpSync(join(HERE, f), join(dir, f));
  cpSync(join(HERE, 'vendor'), join(dir, 'vendor'), { recursive: true });
  symlinkSync(join(HERE, 'node_modules'), join(dir, 'node_modules'));
  const file = join(dir, 'vendor', 'canyon.js');
  let src = readFileSync(file, 'utf8');
  const r = rng(seed * 7919 + 13);
  const harmonics = [[2, .085], [3, .085], [4, .045], [5, .03], [7, .012]].map(([k, a]) => [k, +(a * (.75 + .5 * r())).toFixed(4), +(r() * Math.PI * 2).toFixed(3)]);
  const noiseSeed = 1000 + Math.floor(r() * 1e6);
  const before = src;
  src = src.replace('const noise = createNoise(19);', `const noise = createNoise(${noiseSeed});`)
    .replace(/const R0 = 23, HARMONICS = \[[^\n]*\];/, `const R0 = 23, HARMONICS = ${JSON.stringify(harmonics)};`);
  if (src === before || !src.includes(`createNoise(${noiseSeed})`)) throw new Error('build-course: canyon.js has changed; its seed lines were not found');
  writeFileSync(file, src);
  // (his canyon's tightest bend is 8.8 m in radius, wider than the slot strays from its centreline, so the wall grids
  // never fold over themselves: a course whose loop bends tighter than 8.5 m is refused)
  const probe = spawnSync(process.execPath, ['--input-type=module', '-e',
    `import { curvature, LENGTH } from ${JSON.stringify('file://' + file)}; let m = 0; for (let t = 0; t < LENGTH; t += .05) m = Math.max(m, Math.abs(curvature(t))); console.log(JSON.stringify({ length: LENGTH, radius: 1 / m }));`], { encoding: 'utf8' });
  const shape = JSON.parse(probe.stdout.trim());
  console.log(`course ${seed}: noise ${noiseSeed}, harmonics ${JSON.stringify(harmonics)}, loop ${shape.length.toFixed(1)} m, tightest bend ${shape.radius.toFixed(2)} m`);
  if (shape.radius < 8.5) { console.error(`course ${seed}: its loop bends tighter than 8.5 m: refused (another seed)`); rmSync(dir, { recursive: true, force: true }); process.exitCode = 1; continue; }
  if (checkOnly) { rmSync(dir, { recursive: true, force: true }); continue; }
  // (the copy's build packs into the game's assets under the course's name)
  const out = resolve(HERE, '../../assets', `course-${seed}.bin`);
  let build = readFileSync(join(dir, 'build-canyon.mjs'), 'utf8');
  build = build.replace("const packed = resolve(HERE, '../../assets/canyon.bin');", `const packed = ${JSON.stringify(out)};`);
  writeFileSync(join(dir, 'build-canyon.mjs'), build);
  const res = spawnSync(process.execPath, [join(dir, 'build-canyon.mjs'), join(dir, 'canyon-raw.bin'), ...threads], { stdio: 'inherit' });
  if (res.status !== 0) process.exit(res.status ?? 1);
  if (!existsSync(out)) throw new Error(`build-course: ${out} was not written`);
  rmSync(join(dir, 'canyon-raw.bin'), { force: true });
}
