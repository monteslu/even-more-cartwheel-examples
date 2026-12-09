// emberthrone load gate: the time the cart takes to build its world (romdev's load call runs it whole), and the search
// that took most of it. games/common/coplanar.c lays faces that share a plane apart at load; finding them tested every
// pair of faces in each cell of its grid, and the regions' crowded cells (thousands of faces whose boxes all overlap:
// leaf cards, a kit's parts through each other) made that about four fifths of the world's build. On a host squeezed
// for processor time the load then ran past the five minutes a program survey waits for it, at whichever preset the
// run was on. The search now sorts a crowded cell's faces by the way they face and tests a face against the ones
// facing its way or the opposite way only; the pairs and their order are the same.
//   load     the wall time of the load call, ms
//   same     COPLANAR_PAIRS_CHECK=1: the cart runs both searches on every set of faces and stops on any difference
//            (the load would fail); the corners moved are the same count
// Held: the load under LOAD_MS, the checked load succeeds with the same count.
// Control, which must fail: the plain search alone (COPLANAR_PAIRS_OLD=1) against the bound the new one is held to
// here: RATIO times this run's own load (a bound in ms would follow the host's speed).
// Run: node tests/emberthrone-load.mjs [--gpu gl|webgpu] [--no-controls] [--load ms] [--ratio 1.5]
import { openCart } from './lib/romdev.mjs';

const arg = (n, d) => { const i = process.argv.indexOf(n); return i > 0 ? process.argv[i + 1] : d; };
const gpu = arg('--gpu', 'gl');
const LOAD_MS = +arg('--load', 240000), RATIO = +arg('--ratio', 1.5);

async function load(env) {
  const t0 = Date.now();
  let h;
  try {
    h = await openCart('emberthrone', { gpu, tag: 'etload', load: { firstCommand: env ? `env ${env} -- test_run` : 'test_run' } });
  } catch (e) { return { err: e.message, ms: Date.now() - t0 }; }
  const ms = Date.now() - t0;
  try {
    await h.step(2);
    const s = await h.state();
    return { ms, moved: s['level.coplanar_moved'] };
  } catch (e) {
    return { err: e.message, ms };
  } finally { await h.close(); }
}
let bad = 0;
const say = (good, what) => { if (!good) bad++; console.log(`${good ? 'ok  ' : 'FAIL'} ${what}`); };
const show = (r) => (r.err ? `failed after ${r.ms} ms: ${r.err}` : `${r.ms} ms, ${r.moved} corners moved`);

const fast = await load('');
say(!fast.err && fast.ms <= LOAD_MS && fast.moved > 0, `${gpu} load: ${show(fast)} (bound ${LOAD_MS} ms)`);
const both = await load('COPLANAR_PAIRS_CHECK=1');
say(!both.err && both.moved === fast.moved, `${gpu} both searches on every set of faces, the same pairs in the same order: ${show(both)}`);
if (!process.argv.includes('--no-controls')) {
  const old = await load('COPLANAR_PAIRS_OLD=1');
  const bound = Math.round(fast.ms * RATIO);
  say(!fast.err && !old.err && old.ms > bound, `${gpu} control (the plain search alone) fails the bound as it must: ${show(old)} against ${bound} ms (${RATIO} times this run's load)`);
  say(!old.err && old.moved === fast.moved, `${gpu} control moves the same corners: ${old.moved}`);
}
process.exit(bad ? 1 : 0);
