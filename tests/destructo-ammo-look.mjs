// destructo aim path frames for review, through romdev: the first level's aiming screen with each ammunition loaded in
// turn (shot, heavy ball, charge: West between them) and the aim left where it is. The path must keep its reach and
// its end, only its beads' tint changing. --control: the speeds each ammunition had before (AMMO_SPEED_CONTROL: 62, 40
// and 28 m/s), where the path fell short and moved with the ammunition (the "before").
// Run: node tests/destructo-ammo-look.mjs <outdir> [--control] [--gpu gl|webgpu]
import { mkdirSync } from 'node:fs';
import { join } from 'node:path';
import { openCart, gpusArg, call } from './lib/romdev.mjs';

const out = process.argv[2];
if (!out) { console.error('usage: destructo-ammo-look.mjs <outdir> [--control] [--gpu gl|webgpu]'); process.exit(2); }
mkdirSync(out, { recursive: true });
const control = process.argv.includes('--control');
const gpu = gpusArg()[0] === 'gl' && !process.argv.includes('--gpu') ? 'webgpu' : gpusArg()[0];
const tap = (f, b, n = 3) => ({ frame: f, buttons: [b], until: f + n });
const h = await openCart('destructo', { gpu, tag: 'ammo-look' });
const tag = control ? 'before' : 'after';
try {
  if (control) await h.command('dm set AMMO_SPEED_CONTROL 1');
  /* a timeline leaves the host at its last window's end (romdev runs the schedule): the frames after it are counted here */
  let at = h.frame;
  const seg = async (entries, to) => { await call('input', { op: 'timeline', timeline: entries }, h.session); at = Math.max(...entries.map((e) => e.until)); if (to > at) await h.step(to - at), at = to; };
  const f0 = at;
  /* Play, join, Start, the first level; then the launcher raised a little (the path's arc shows) */
  await seg([tap(f0 + 20, 'south'), tap(f0 + 40, 'south'), tap(f0 + 60, 'start'), tap(f0 + 90, 'south'), tap(f0 + 310, 'up', 30)], f0 + 420);
  { const b = h.frame; await h.command('freefire 1'); at += h.frame - b; } /* every ammunition in stock (level 1 gives no charge) */
  const names = ['shot', 'heavy', 'charge'];
  for (let a = 0; a < 3; a++) {
    if (a) await seg([tap(at + 2, 'west', 6)], at + 30);
    const st = await h.state();
    console.log(`${tag} ${names[a]}: aim.ammo ${st['aim.ammo']}`);
    await h.shot(join(out, `${tag}-${a + 1}-${names[a]}.png`));
  }
} catch (e) { console.error(e.message); await h.close(); process.exit(1); }
await h.close();
console.log('frames in', out);
