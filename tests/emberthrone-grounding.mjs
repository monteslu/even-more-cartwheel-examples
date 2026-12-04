// emberthrone grounding: nothing in the world floats. The game builds the whole world (every region at once) and checks
// every prop's base against the walkable ground under it (terrain, steps, floors), every building box's foot
// against what is under its corners, every scattered tree and stone's base on the terrain, every cliff rock's base under
// the land as each terrain level that can draw it at its distance draws it (world.c drawn_h) and every ledge plant on its
// rock; anything more than 3 cm off counts (ADV_GROUND_CHECK=1 prints the totals).
// The check must find none, over at least 60 props, 100 boxes, 50 scattered things and 1000 cliff rocks. CONTROLS that must
// fail: the same build with one meadow tree lifted half a metre (ADV_FLOAT_BUG=1), with one cliff rock lifted half a
// metre clear of the land (ADV_FLOAT_BUG=cliff), and with the far cliff rocks seated by the height lookup alone, the way
// rocks that floated off a far face from 30 m were placed (ADV_FLOAT_BUG=cliff-lookup). Then a 600-frame walk checks every
// shown tree's foot against the land as the terrain drew it for the camera (the trees follow the drawn surface,
// cw_terrain_follow), with a control that leaves them on the height lookup (ADV_PROBE_TREES_NOFOLLOW=1) and must find one
// over it. Software GL, off the shared GPU.
//
//   node tests/emberthrone-grounding.mjs
import { spawnSync } from 'node:child_process';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
// software GL, but under the GPU suite lock all the same (a render run loads the machine; the timing suites need it quiet)
if (!process.env.CW_GPU_SUITE_INNER) {
  const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), 'emberthrone-grounding', 'node', fileURLToPath(import.meta.url), ...process.argv.slice(2)],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
  process.exit(r.status ?? 1);
}
const exe = join(ROOT, 'build/native/games/emberthrone/emberthrone_auto');
function run(extra = {}) {
  const env = { ...process.env, LIBGL_ALWAYS_SOFTWARE: '1', SDL_VIDEODRIVER: 'offscreen', SDL_AUDIODRIVER: 'dummy', CW_GPU: 'gl', CW_FRAMES: '3', CW_WARMUP_SPREAD: '0',
    CW_PAK: exe + '.cwpak', ADV_GROUND_CHECK: '1', ...extra };
  const r = spawnSync(exe, [], { env, encoding: 'utf8', timeout: 300000, maxBuffer: 1 << 26 });
  const out = (r.stdout || '') + (r.stderr || '');
  const m = /adv-ground props=(\d+) boxes=(\d+) scatter=(\d+) floating=(\d+) worst_cm=(\d+) cliffs=(\d+)/.exec(out);
  return { status: r.status, m: m && { props: +m[1], boxes: +m[2], scatter: +m[3], floating: +m[4], worst: +m[5], cliffs: +m[6] }, lines: out.split('\n').filter((l) => /floats/.test(l)) };
}
let bad = 0;
const r = run();
if (!r.m || r.status !== 0) { bad++; console.log(`FAIL no check ran (status ${r.status})`); }
else if (r.m.floating || r.m.props < 60 || r.m.boxes < 100 || r.m.scatter < 50 || r.m.cliffs < 1000) { bad++; console.log(`FAIL ${r.m.floating} floating of ${r.m.props} props, ${r.m.boxes} boxes, ${r.m.scatter} scattered stones and ${r.m.cliffs} cliff rocks (worst ${r.m.worst} cm)\n  ${r.lines.slice(0, 10).join('\n  ')}`); }
else console.log(`ok   ${r.m.props} props, ${r.m.boxes} boxes, ${r.m.scatter} scattered stones and ${r.m.cliffs} cliff rocks all on the ground (worst ${r.m.worst} cm)`);
const c = run({ ADV_FLOAT_BUG: '1' });
if (!c.m || !c.m.floating) { bad++; console.log('FAIL control: a tree lifted half a metre was not caught'); }
else console.log(`ok   control fails as it must: ${c.m.floating} floating, worst ${c.m.worst} cm`);
const c2 = run({ ADV_FLOAT_BUG: 'cliff' });
if (!c2.m || !c2.m.floating) { bad++; console.log('FAIL control: a cliff rock lifted clear of the ground was not caught'); }
else console.log(`ok   second control fails as it must: ${c2.m.floating} floating (a cliff rock lifted), worst ${c2.m.worst} cm`);
const c3 = run({ ADV_FLOAT_BUG: 'cliff-lookup' });
if (!c3.m || !c3.m.floating) { bad++; console.log('FAIL control: cliff rocks seated by the height lookup alone were not caught'); }
else console.log(`ok   third control fails as it must: ${c3.m.floating} floating (far cliff rocks seated by the height lookup), worst ${c3.m.worst} cm`);
// the trees on the land as drawn: 600 frames of the meadow walk, every 100 the shown trees' feet against the terrain as
// it drew them (past the finest level's reach a coarser level draws a slope off the height lookup; the trees follow it,
// cw_terrain_follow). CONTROL: the trees left on the lookup (ADV_PROBE_TREES_NOFOLLOW=1) must float somewhere on the walk.
function walk(extra = {}) {
  const env = { ...process.env, LIBGL_ALWAYS_SOFTWARE: '1', SDL_VIDEODRIVER: 'offscreen', SDL_AUDIODRIVER: 'dummy', CW_GPU: 'gl', CW_FRAMES: '600', CW_WARMUP_SPREAD: '0',
    CW_PAK: exe + '.cwpak', ADV_TREE_DRAWN_CHECK: '100', ...extra };
  const r = spawnSync(exe, [], { env, encoding: 'utf8', timeout: 900000, maxBuffer: 1 << 26 });
  const rows = [...((r.stdout || '') + (r.stderr || '')).matchAll(/adv-trees-drawn frame=(\d+) x=-?\d+ z=-?\d+ shown=(\d+) floating=(\d+) worst_cm=(-?\d+)/g)]
    .map((m) => ({ shown: +m[2], floating: +m[3], worst: +m[4] }));
  return { status: r.status, rows, shown: rows.reduce((a, x) => a + x.shown, 0), floating: rows.reduce((a, x) => a + x.floating, 0), worst: Math.max(0, ...rows.map((x) => x.worst)) };
}
const w = walk();
if (w.status !== 0 || w.rows.length < 5 || w.shown < 300) { bad++; console.log(`FAIL the tree walk ran no check (status ${w.status}, ${w.rows.length} checks, ${w.shown} trees)`); }
else if (w.floating) { bad++; console.log(`FAIL ${w.floating} tree feet over the land as drawn on the walk (worst ${w.worst} cm)`); }
else console.log(`ok   ${w.shown} shown trees over ${w.rows.length} checks of the walk, every foot on the land as drawn (worst ${w.worst} cm)`);
const wc = walk({ ADV_PROBE_TREES_NOFOLLOW: '1' });
if (!wc.floating) { bad++; console.log('FAIL control: trees left on the height lookup were not caught over the land as drawn'); }
else console.log(`ok   fourth control fails as it must: ${wc.floating} tree feet over the land as drawn with the trees on the height lookup (worst ${wc.worst} cm)`);
process.exit(bad ? 1 : 0);
