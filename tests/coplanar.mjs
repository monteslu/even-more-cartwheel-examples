// No surface fights another for the depth test. Two faces in one plane, facing the same way and overlapping (a trim
// laid flush on a wall, a deck on a platform top, boxes sharing a face) have no depth order: the depth test picks one
// or the other pixel by pixel, differently as the camera moves, and patches of the picture swap between the two
// surfaces' look frame to frame. The games build their worlds in code, so every level is checked as it is built.
//
// Destructo's levels run as carts on romdev instead: tests/destructo-coplanar.mjs (no native game runs for it).
// Each scene (every map, level, park and table of the other 3D games) runs natively for a few frames and answers the debug
// command `coplanar` (games/common/coplanar.c): the overlapping same-plane pairs among every drawn depth-tested mesh
// and instance in world space, by the region (scene node) they hang under. Every scene must have none.
// The command reads geometry only, so the runs draw with Mesa's software GL (off the shared GPU), under the GPU suite
// lock all the same (a render run loads the machine; the timing suites need it quiet).
//
// CONTROLS, which must fail: `coplanar selftest` (the detector on made-up faces: a doubled face, a face laid on a
// bigger one and a face 0.5 mm over another must count; a neighbour sharing an edge, a face 5 mm over another and a
// single-sided face turned away must not), and the first scene of each game with COPLANAR_CONTROL=1 (a doubled face
// added to the real scene, which the scan must find).
// --unfixed: every scene as built before the separation (COPLANAR_SEPARATE=0): the counts the fix took to zero (this
// run is expected to fail wherever a game had pairs).
//
// Run: node tests/coplanar.mjs [game ...] [--unfixed] [--jobs N]   (holds the GPU suite lock)
import { spawn, spawnSync } from 'node:child_process';
import { existsSync, readFileSync } from 'node:fs';
import { availableParallelism } from 'node:os';
import { join, resolve, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..');
if (!process.env.CW_GPU_SUITE_INNER) { /* one hold of the lock a game (a hold is cut off after 15 minutes) */
  const argv = process.argv.slice(2), games = argv.filter((x, i) => !x.startsWith('--') && argv[i - 1] !== '--jobs'), flags = argv.filter((x) => !games.includes(x));
  let status = 0;
  for (const g of games.length ? games : ['towers', 'emberthrone', 'skate', 'pinball']) {
    const r = spawnSync('node', [join(ROOT, 'deps/cartwheel-engine/tools/with-gpu-suite.mjs'), `coplanar-${g}`, 'node', fileURLToPath(import.meta.url), g, ...flags],
      { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } });
    if (r.status !== 0) status = r.status ?? 1;
  }
  process.exit(status);
}
const args = process.argv.slice(2);
const UNFIXED = args.includes('--unfixed');
// The runs share the machine's CPUs: llvmpipe keeps all of a run's threads busy, so runs beyond the CPUs do not finish
// sooner, each only takes longer, and every run's time limit counts from its own start. Four runs of four threads on
// a 4-CPU CI runner made each run about four times slower: park 3 of skate (144k faces, 150 frames) took 500 s of its
// 600 s on a fast 4-CPU machine and went over on the slower runners (an EPYC 7763 or a Xeon 8370C), 2 runs in 20.
// So at most one llvmpipe thread a CPU in all: two runs of two threads on the runner, park 3 in 170 to 310 s, the
// whole scan no slower.
const CPUS = availableParallelism();
const JOBS = Number(args[args.indexOf('--jobs') + 1]) || Math.max(1, Math.min(4, Math.floor(CPUS / 2)));
const THREADS = Math.max(1, Math.floor(CPUS / JOBS));
const LIMIT_S = 600; /* a run's time limit (the longest, park 3 of skate, takes about 110 s on 4 fast CPUs of its own) */
const only = args.filter((a, i) => !a.startsWith('--') && args[i - 1] !== '--jobs');

const range = (n, f) => Array.from({ length: n }, (_, i) => f(i));
const towerMaps = Number(readFileSync(join(ROOT, 'games/towers/assets/maps/count.txt'), 'utf8').trim());
const GAMES = {
  towers: range(towerMaps, (i) => ({ name: `map ${i + 1}`, app: 'towers_auto', frames: 90, env: { TOWERS_MAP: String(i + 1) }, field: 'game.map' })),
  // (the meadow's eight foliage layers out, ADV_PROBE_NOFOLIAGE: kit plants the engine scatters at random places and
  // turns, so no two share a plane, and their hundreds of thousands of card faces took the scan past an hour; every
  // mesh the game builds or places is still scanned. The scan reads geometry only, so the run draws cheaply (no sun
  // shadow, the terrain at its lowest shading, no bloom or TAA) for 40 frames: the same 261 meshes and faces as at 120,
  // in 187 s on two cores where 120 frames of the full picture took over 300)
  emberthrone: [{ name: 'the world', app: 'emberthrone_auto', frames: 40, env: { ADV_PROBE_NOFOLIAGE: '1', ADV_PROBE_NOSHADOW: '1', ADV_PROBE_TERRAINQ: '0', ADV_PROBE_NOBLOOM: '1', ADV_PROBE_NOTAA: '1' }, field: 'game.region' }],
  skate: range(5, (i) => ({ name: `park ${i}`, app: 'skate_auto', frames: 150, env: { SKATE_PARK: String(i) }, field: 'game.park' })),
  pinball: range(3, (i) => ({ name: `table ${i}`, app: 'pinball_auto', frames: 90, env: { PINBALL_TABLE: String(i) }, field: 'game.table' })),
};

const SETTLED = {}; /* destructo's settled-block allowances moved with its leg to tests/destructo-coplanar.mjs */

function binary(app) {
  const f = join(ROOT, 'build/native/apps', `${app}.json`);
  if (!existsSync(f)) throw new Error(`${app} is not built natively: scripts/build.sh ${app}`);
  return JSON.parse(readFileSync(f, 'utf8')).binary;
}

/** one native run on the software rasterizer: the replies of CW_DEBUG_CMDS, in order */
function run(app, frames, env, cmds) {
  const e = { ...process.env, ...env, CW_FRAMES: String(frames), CW_DEBUG_CMDS: cmds.join(';'), CW_GPU: 'gl', LIBGL_ALWAYS_SOFTWARE: '1',
    SDL_VIDEODRIVER: 'offscreen', SDL_AUDIODRIVER: 'dummy', LP_NUM_THREADS: String(THREADS), CW_WARMUP_SPREAD: '0' };
  for (const k of ['DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DRI_PRIME', 'CW_SCREENSHOT', 'CW_FRAME_DUMP']) delete e[k];
  if (!UNFIXED) delete e.COPLANAR_SEPARATE;
  return new Promise((ok, no) => {
    const p = spawn(binary(app), [], { stdio: ['ignore', 'pipe', 'pipe'], env: e });
    let out = '', err = '';
    p.stdout.on('data', (d) => { out += d; });
    let glLine = '';
    p.stderr.on('data', (d) => { err = (err + d).slice(-4000); if (!glLine) glLine = (/GL: [^|\n]*\| ([^|\n]*)/.exec(err) || [])[1] || ''; });
    const t0 = Date.now();
    let killed = false;
    const t = setTimeout(() => { killed = true; p.kill('SIGKILL'); }, LIMIT_S * 1000);
    p.on('exit', (c, sig) => {
      clearTimeout(t);
      const secs = Math.round((Date.now() - t0) / 1000);
      const replies = (out + '\n' + err).split('\n').filter((l) => l.startsWith('{')).map((l) => JSON.parse(l));
      if (!/llvmpipe|softpipe/.test(glLine)) { no(new Error(`${app}: drew on ${glLine.trim() || 'no GL renderer it named'}, not the software rasterizer`)); return; }
      if (c !== 0 || replies.length < cmds.length) no(new Error(`${app} ${JSON.stringify(env)}: ${killed ? `over its ${LIMIT_S} s limit (${JOBS} runs of ${THREADS} threads on ${CPUS} CPUs)` : sig ? `killed by ${sig} after ${secs} s` : `exit ${c} after ${secs} s`}, ${replies.length} replies of ${cmds.length}: ${err.trim().split('\n').slice(-3).join(' | ')}`));
      else ok(Object.assign(replies.slice(-cmds.length), { secs }));
    });
  });
}

async function pool(jobs, n, fn) {
  const out = new Array(jobs.length);
  let next = 0;
  await Promise.all(range(Math.min(n, jobs.length), async () => { while (next < jobs.length) { const i = next++; out[i] = await fn(jobs[i]); } }));
  return out;
}

const names = only.length ? only : Object.keys(GAMES);
console.log(`${JOBS} runs at a time, ${THREADS} llvmpipe threads each, on ${CPUS} CPUs; a run's limit ${LIMIT_S} s`);
let bad = 0;
const totals = {};
for (const game of names) {
  const scenes = GAMES[game];
  if (!scenes) { console.log(`no such game: ${game} (${Object.keys(GAMES).join(', ')})`); process.exit(2); }
  const env = UNFIXED ? { COPLANAR_SEPARATE: '0' } : {};
  const jobs = scenes.map((s) => ({ s, cmds: ['coplanar', `fields ${s.field}`] }));
  // the controls: the detector on made-up faces, and a doubled face added to the first scene
  jobs.push({ s: { ...scenes[0], name: `${scenes[0].name}, COPLANAR_CONTROL`, env: { ...scenes[0].env, COPLANAR_CONTROL: '1' } }, cmds: ['coplanar selftest', 'coplanar'], control: true });
  const res = await pool(jobs, JOBS, async (j) => { try { return await run(j.s.app, j.s.frames, { ...env, ...j.s.env }, j.cmds); } catch (e) { return e; } });
  totals[game] = 0;
  for (let i = 0; i < jobs.length; i++) {
    const j = jobs[i], r = res[i];
    if (r instanceof Error) { bad++; console.log(`FAIL ${game} ${j.s.name}: ${r.message}`); continue; }
    if (j.control) {
      const [st, sc] = r, found = sc.regions.find((g) => g.name.includes('COPLANAR_CONTROL'));
      if (!st.selftest) { bad++; console.log(`FAIL ${game}: the detector's selftest: ${st.why}`); } else console.log(`ok   ${game}: the detector's selftest (a doubled face, a laid face and a 0.5 mm gap count; a shared edge, a 5 mm gap and a face turned away do not)`);
      if (!found) { bad++; console.log(`CONTROL PASSED (a failure): ${game} ${j.s.name}: the doubled face went unseen`); } else console.log(`ok   control fails as it must (${game} ${j.s.name}): ${found.pairs} pairs in the doubled face`);
      continue;
    }
    const [sc, fl] = r;
    totals[game] += sc.pairs;
    const where = `${game} ${j.s.name} (${j.s.field} ${JSON.stringify(fl[j.s.field])}, ${r.secs} s): ${sc.meshes} meshes, ${sc.faces} faces`;
    if (!sc.faces) { bad++; console.log(`FAIL ${where}: nothing drawn to check`); continue; }
    if (!sc.pairs) { console.log(`ok   ${where}, no pairs${sc.moved ? ` (${sc.moved} vertices moved apart at the build)` : ''}`); continue; }
    const allow = !UNFIXED && SETTLED[game] ? SETTLED[game][scenes.indexOf(j.s)] : undefined;
    if (allow !== undefined && sc.pairs <= allow) { console.log(`ok   ${where}, ${sc.pairs} pairs of leaning settled blocks (at most ${allow})`); continue; }
    bad++;
    console.log(`FAIL ${where}, ${sc.pairs} overlapping same-plane pairs:`);
    for (const g of sc.regions.slice(0, 12)) console.log(`       ${String(g.pairs).padStart(6)}  ${g.name}  (widest ${g.width_mm} mm, at [${g.at.join(", ")}])`);
  }
}
console.log(`pairs: ${Object.entries(totals).map(([g, n]) => `${g} ${n}`).join(', ')}${UNFIXED ? ' (as built, COPLANAR_SEPARATE=0)' : ''}`);
process.exit(bad ? 1 : 0);
