// emberthrone load gate: how long a player waits for the world. The cart is loaded as a player's host loads it (the real
// clock, no fixed seed, 60 frames a second) and run until the loading screen is through.
//
// games/common/coplanar.c lays faces that share a plane apart; finding them is a search of the whole world, 15 s of a 25 s
// load on a fast machine (one worker's processor time, however many frames were drawn meanwhile). Its result is kept in
// the cart (assets/world/coplanar.bin, written by games/emberthrone/tools/bake-coplanar.mjs) with a hash of the world it
// was made from; a world that is not that one is searched again, slowly, so a stale file fails here.
//   load      the seconds from the load call to the end of the loading screen, under LOAD_S
//   baked     all eight regions laid apart from the file
//   step      the longest step of the world's build (one frame under the loading screen), under STEP_MS
//   same      the world the file gives is the one the search gives, to the bit (a hash of every mesh's corners, places
//             and instances), and the same count of corners moved
// Controls, which must fail: the search (COPLANAR_SEARCH=1) against the time (LOAD_S, or RATIO times this run's load when
// that is less: a slow host's own measure) and against baked; the world built in one frame (ADV_LOAD_WHOLE=1) against step.
//   --search  also the search itself: both searches (the fast one and the plain one, COPLANAR_PAIRS_CHECK=1) on every set
//             of faces, the cart stopping on any difference (minutes)
// Run: node tests/emberthrone-load.mjs [--gpu gl|webgpu] [--no-controls] [--search] [--load s] [--step ms] [--ratio 1.5]
import { openCart } from './lib/romdev.mjs';

const arg = (n, d) => { const i = process.argv.indexOf(n); return i > 0 ? process.argv[i + 1] : d; };
const gpu = arg('--gpu', 'gl');
const LOAD_S = +arg('--load', 16), STEP_MS = +arg('--step', 250), RATIO = +arg('--ratio', 1.5);
const REGIONS = 8, GIVE_UP_S = 240;
let bad = 0;
const say = (good, what) => { if (!good) bad++; console.log(`${good ? 'ok  ' : 'FAIL'} ${gpu} ${what}`); };
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const facts = (s) => ({ moved: s['level.coplanar_moved'], baked: s['level.coplanar_baked'], hash: s['level.coplanar_hash'], step: s['level.load_step_ms'], at: s['level.load_step_at'] });

// a player's load: half a second of frames at a time, no faster than 60 a second
async function play(env) {
  const t0 = Date.now();
  let h;
  try {
    h = await openCart('emberthrone', { gpu, seed: null, tag: 'etload', load: env ? { firstCommand: `env ${env}` } : {} });
    for (;;) {
      const t = Date.now();
      await h.step(30);
      const s = await h.state(), l = s['cw.loading'], secs = (Date.now() - t0) / 1000;
      if (l[1] > 0 && l[0] >= l[1]) return { secs, frames: h.frame, ...facts(s) };
      if (secs > GIVE_UP_S) return { err: `still loading after ${secs.toFixed(0)} s (${l})` };
      await sleep(Math.max(0, 500 - (Date.now() - t)));
    }
  } catch (e) { return { err: e.message }; } finally { if (h) await h.close(); }
}
// the whole build inside the load call (a fixed seed)
async function build(env) {
  let h;
  try {
    h = await openCart('emberthrone', { gpu, tag: 'etload', load: { firstCommand: `env ${env} -- test_run` } });
    await h.step(2);
    return facts(await h.state());
  } catch (e) { return { err: e.message }; } finally { if (h) await h.close(); }
}
const show = (r) => (r.err ? `failed: ${r.err}` : `${r.secs.toFixed(1)} s, ${r.frames} frames, ${r.baked} regions baked, longest build step ${r.step} ms (step ${r.at})`);

const load = await play('');
say(!load.err && load.secs <= LOAD_S, `load: ${show(load)} (bound ${LOAD_S} s)`);
say(!load.err && load.baked === REGIONS, `the world is the one baked: ${load.baked} of ${REGIONS} regions (else run games/emberthrone/tools/bake-coplanar.mjs)`);
say(!load.err && load.step <= STEP_MS, `longest build step ${load.step} ms (step ${load.at}, bound ${STEP_MS} ms)`);
const bake = await build('COPLANAR_HASH=1'), search = await build('COPLANAR_HASH=1 COPLANAR_SEARCH=1');
say(!bake.err && !search.err && bake.baked === REGIONS && search.baked === 0 && bake.hash !== 0 && bake.hash === search.hash && bake.moved === search.moved && bake.moved > 0,
  `baked and searched worlds the same: hash ${bake.hash} and ${search.hash}, ${bake.moved} and ${search.moved} corners moved ${bake.err || search.err || ''}`);
if (!process.argv.includes('--no-controls')) {
  const old = await play('COPLANAR_SEARCH=1'), bound = Math.min(LOAD_S, load.secs * RATIO);
  say(!old.err && old.secs > bound && old.baked === 0, `control (the search at load) fails the time and the bake as it must: ${show(old)} against ${bound.toFixed(1)} s`);
  const moved = await build('COPLANAR_HASH=1 COPLANAR_SEPARATE=0');
  say(!moved.err && moved.hash !== bake.hash, `control (nothing laid apart) has another hash as it must: ${moved.hash}`);
  const whole = await play('ADV_LOAD_WHOLE=1');
  say(!whole.err && whole.step > STEP_MS, `control (the world built in one frame) fails the step as it must: ${show(whole)}`);
}
if (process.argv.includes('--search')) {
  const both = await build('COPLANAR_PAIRS_CHECK=1');
  say(!both.err && both.moved === load.moved, `both searches on every set of faces, the same pairs in the same order: ${both.err || `${both.moved} corners moved`}`);
}
process.exit(bad ? 1 : 0);
