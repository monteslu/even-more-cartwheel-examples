// Ember Throne: one keyboard seats one player. The game binds no keys; every wasmcart host maps the keyboard to pad 0
// with its own keymap (Enter to Start, Space to South), so a keyboard player is pad 0 and nothing else. Through
// romdev, on the cart: the title's Start and then play's presses (South, Start for the pause and back), each as the
// host's keymap delivers the keyboard (pad 0 only), and the shell's player count (shell.players) is read after each.
//   one seat   pad 0 alone: exactly one player from the title through the drop-in presses of play
//   control    the same presses with the raw keys alongside pad 0 (Enter with Start, Space with South), as a host that
//              passes the keyboard twice would: the shell's join reads a raw Enter or Space as a second person, so this
//              must seat two (the measurement can see a second seat)
//   prompts    then in play a raw key alone (a key outside a host's keymap): P1's prompts stay on the pad's glyphs
//              (the engine's prompt.devices[0] stays 1, games/common/pad_prompts.h); the build before this change
//              turns them to the keyboard (2), which binds nothing there now: run it with --cart to see that fail
// --cart <path> runs another build (the release before, say) instead of build/cart-wgpu/carts/emberthrone.wasc.
//   node tests/emberthrone-one-seat.mjs [--gpu gl|webgpu] [--cart <path>] [--no-control]
import { mkdirSync } from 'node:fs';
import { join, resolve, dirname, basename } from 'node:path';
import { ROOT, openCart, call } from './lib/romdev.mjs';

const argv = process.argv.slice(2);
const opt = (k, d) => (argv.includes(k) ? argv[argv.indexOf(k) + 1] : d);
const gpu = opt('--gpu', 'gl');
const cart = opt('--cart', null);
if (cart) process.env.DESTRUCTO_CART_DIR = dirname(resolve(cart));
const app = cart ? basename(cart, '.wasc') : 'emberthrone';
const OUT = join(ROOT, 'out/emberthrone-one-seat');
mkdirSync(OUT, { recursive: true });
const SCREEN = ['loading', 'title', 'join', 'play', 'pause', 'settings', 'page'];

async function run(raw) {
  const tag = raw ? 'control' : 'one-seat';
  const h = await openCart(app, { gpu, tag: `one-seat-${tag}` });
  const seen = [];
  const read = async (what) => {
    const s = await h.state();
    seen.push(`${what}: ${SCREEN[s['shell.screen']] ?? s['shell.screen']} players ${s['shell.players']}`);
    return s;
  };
  // a press held 4 frames then 30 frames let go, in one request; the keyboard's raw keys alongside it in the control
  const press = (button, key) => call('input', { op: 'sequence', steps: [
    { input: { ports: [{ [button]: true }], ...(raw ? { keys: [key] } : {}) }, frames: 4 },
    { input: { ports: [{}] }, frames: 30 }] }, h.session);
  try {
    let s;
    for (let i = 0; i < 40; i++) { await h.step(30); s = await h.state(); if (s['shell.screen'] >= 1) break; } // loading
    await h.step(60);
    await read('the title');
    await press('start', 'return');
    for (let i = 0; i < 20; i++) { await h.step(30); s = await h.state(); if (s['shell.screen'] !== 1) break; }
    if (s['shell.screen'] === 2) await press('start', 'return'); // a join screen: Start plays
    await h.step(120);
    s = await read('after Start');
    for (let i = 0; i < 3; i++) await press('south', 'space'); // play: South (a drop-in press on a free pad)
    await read('after South x3 in play');
    await press('start', 'return'); // pause
    await press('start', 'return'); // back to play
    await h.step(30);
    s = await read('after the pause and back');
    let dev = null;
    if (!raw) {
      await call('input', { op: 'sequence', steps: [{ input: { ports: [{}], keys: ['w'] }, frames: 20 }, { input: { ports: [{}] }, frames: 2 }] }, h.session);
      dev = +(await h.read('prompt.devices'))[0];
      seen.push(`after a raw W alone: prompt.devices[0] ${dev}`);
    }
    await h.shot(join(OUT, `${gpu}-${app}-${tag}.png`));
    return { players: s['shell.players'], screen: s['shell.screen'], dev, seen };
  } finally {
    await h.close();
  }
}

let bad = 0;
const r = await run(false);
const ok = r.players === 1 && r.screen === 3;
console.log(`${ok ? 'ok  ' : 'FAIL'} one seat (${gpu}, ${app}, pad 0 alone): ${r.players} player(s) on ${SCREEN[r.screen]}\n       ${r.seen.join('\n       ')}`);
if (!ok) bad++;
console.log(`${r.dev === 1 ? 'ok  ' : 'FAIL'} prompts (${gpu}, ${app}): after a raw key P1's prompts are on device ${r.dev} (1 the pad)`);
if (r.dev !== 1) bad++;
if (!argv.includes('--no-control')) {
  const c = await run(true);
  const fails = c.players >= 2;
  console.log(`${fails ? 'ok  ' : 'FAIL'} control (${gpu}, ${app}, raw keys alongside pad 0) ${fails ? 'seats two, as it must' : 'did not seat a second player: the check cannot see one'}: ${c.players}\n       ${c.seen.join('\n       ')}`);
  if (!fails) bad++;
}
console.log(bad ? `emberthrone-one-seat: ${bad} failed` : 'emberthrone-one-seat: ok');
process.exit(bad ? 1 : 0);
