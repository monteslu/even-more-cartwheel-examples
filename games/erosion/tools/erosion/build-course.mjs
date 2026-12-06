// Erosion's courses: canyons of our own, each grown by mrdoob's Erosion code (MIT, vendor/LICENSE) from a seed of
// ours. His files stay as they are: for a course, the tools are copied to tools/erosion/out/course-<seed>/ and the
// copy's canyon.js given the course's seed (its noise, which carves the walls, the depth, the openings and the
// beams, and the phases and sizes of the harmonics that lay out its loop in plan); build-canyon.mjs then runs there
// and its packed asset is written to games/erosion/assets/course-<seed>.bin. About five minutes a course.
//   node games/erosion/tools/erosion/build-course.mjs <seed> [<seed> ...] [--threads N] [--dry]
// (--dry: the course's checks only, before the floods and the bake: a second or two)
import { cpSync, mkdirSync, readFileSync, rmSync, symlinkSync, writeFileSync, existsSync, readdirSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { spawnSync } from 'node:child_process';

const HERE = dirname(fileURLToPath(import.meta.url));
const args = process.argv.slice(2), seeds = args.filter((a, i) => /^\d+$/.test(a) && args[i - 1] !== '--threads').map(Number);
const ti = args.indexOf('--threads'), threads = ti >= 0 ? ['--threads', args[ti + 1]] : [];
const checkOnly = args.includes('--check'), dry = args.includes('--dry');
if (!seeds.length) { console.error('usage: build-course.mjs <seed> [<seed> ...]'); process.exit(2); }

// a line of the copy changed, or the build refused (his file has changed under it)
function patch(src, from, to) {
  if (!src.includes(from)) throw new Error(`build-course: a line the course changes was not found: ${from.slice(0, 80)}`);
  return src.replace(from, to);
}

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
  // the course's ground (course-ground.mjs): the copy's floor rises and falls, banks, is cut and kicked up, and what
  // measures from the sand (the walk's heights, the stones' walls' feet) measures from the new floor
  src = patch(src, "import { createNoise, clamp, smoothstep, mix } from './noise.js';", "import { createNoise, clamp, smoothstep, mix } from './noise.js';\nimport { courseGround } from '../course-ground.mjs';");
  src = patch(src, '  const toWall = Math.min(u - (s.centre - s.left), s.centre + s.right - u);', '  const toWall = COURSE.toWall(t, u, s);');
  src = patch(src, '  return .35 * loopNoise(t, 0, 1 / 30, 0, 20) + .05 * loopNoise(t, u, .9, .9, 22) + bank;',
    '  return .35 * loopNoise(t, 0, 1 / 30, 0, 20) + COURSE.ground(t, u, .05 * loopNoise(t, u, .9, .9, 22)) + bank;');
  src += `\n// The game's course on this canyon (course-ground.mjs).\nexport const COURSE = courseGround(${seed}, { LENGTH, wrap, apart, slot, curvature, centre, START: wrap(BEAMS[Math.min(2, BEAMS.length - 1)].floorT + 8.75) });\n`;
  writeFileSync(file, src);
  const viewer = join(dir, 'vendor', 'viewer.js');
  let vsrc = readFileSync(viewer, 'utf8');
  vsrc = patch(vsrc, "import { BEAMS, LENGTH, apart, centre, depth, floorHeight, opening, slot, wrap } from './canyon.js';", "import { BEAMS, COURSE, LENGTH, apart, centre, depth, floorHeight, opening, slot, wrap } from './canyon.js';");
  vsrc = patch(vsrc, 'for (const y of [1.1, EYE, 2]) { slot(i * STEP, y, _s);', 'for (const y of [1.1, EYE, 2]) { slot(i * STEP, y + COURSE.lift(i * STEP), _s);');
  vsrc = patch(vsrc, 'slot((k - PAD) * STEP, 1.4, _s)', 'slot((k - PAD) * STEP, 1.4 + COURSE.lift((k - PAD) * STEP), _s)');
  // (the walk, and the bot along its line, go round the sinkholes, the quicksand and the trenches' gaps: pushed off
  // them in every pass that eases the line, as it is kept between the walls)
  vsrc = patch(vsrc, '      const u = low < high ? clamp(at.u, low, high) : (low + high) / 2;',
    '      let u = low < high ? clamp(at.u, low, high) : (low + high) / 2;\n      u = COURSE.keepOff(at.t, u, low, high);');
  writeFileSync(viewer, vsrc);
  const geo = join(dir, 'vendor', 'canyon-geometry.js');
  let gsrc = readFileSync(geo, 'utf8');
  gsrc = patch(gsrc, "import { GRID, LENGTH, bowlAt, centre, chipped, depth, floorHeight, hardness, hooked, lipRadius, bowlWeight, seam, slot, wrap, SEAM } from './canyon.js';",
    "import { COURSE, GRID, LENGTH, bowlAt, centre, chipped, depth, floorHeight, hardness, hooked, lipRadius, bowlWeight, seam, slot, wrap, SEAM } from './canyon.js';");
  // (the sand reaches the walls wherever the floor is raised: from the widest the slot is up to there)
  gsrc = patch(gsrc, '    const from = s.centre - s.left - .25, to = s.centre + s.right + .25;', '    const [from, to] = COURSE.sandSpan(t, s.centre - s.left - .25, s.centre + s.right + .25, WORN);');
  gsrc = patch(gsrc, '    const u = s.centre + (side ? s.right - inward : -s.left + inward), from', '    const u = s.centre + (side ? s.right - inward : -s.left + inward);\n    if (!COURSE.bare(t, u)) return;\n    const from');
  gsrc = patch(gsrc, '  const rowPlaces = new Map();', '  const rowPlaces = new Map(), WORN = wornSlot(eroded);');
  gsrc = patch(gsrc, '    slotHere(t, .05, s); centre(t, c);', '    slotHere(t, .05 + COURSE.lift(t), s); centre(t, c);');
  gsrc = patch(gsrc, '      slotHere(t, .05, s);\n', '      slotHere(t, .05 + COURSE.lift(t), s);\n');
  writeFileSync(geo, gsrc);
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
  const res = spawnSync(process.execPath, [join(dir, 'build-canyon.mjs'), join(dir, 'canyon-raw.bin'), ...threads], { stdio: 'inherit', env: { ...process.env, ...(dry ? { EROSION_CHECK_ONLY: '1' } : {}) } });
  if (dry) { rmSync(dir, { recursive: true, force: true }); if (res.status) process.exitCode = res.status; continue; }
  if (res.status !== 0) process.exit(res.status ?? 1);
  if (!existsSync(out)) throw new Error(`build-course: ${out} was not written`);
  rmSync(join(dir, 'canyon-raw.bin'), { force: true });
}
