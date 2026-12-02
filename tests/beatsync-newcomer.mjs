// beatsync's newcomer gate: can someone who has never seen the game finish a song on Easy from what the screen shows?
//
// A bot plays the real cart through romdev, on GL and WebGPU, as a newcomer would:
//   - it reaches the song through the menus with presses (Play on the title, the first song, Easy);
//   - it knows only the on-screen cue: the next note on the rivers (which river it rides, and how far it still has to
//     come down to the gate, as the debug fields cue.lane, cue.ms and song.ms give them: what the rivers draw) and the
//     how-to of the count-in (each button under its river). Never the chart;
//   - it is a human, not a machine: it presses each note with a timing error (human.sigmaMs about a late bias,
//     human.biasMs) and holds the button about human.pressMs; it looks once a note (the frames up to and through the
//     press, then the next cue), the whole song in one romdev request (romdev's policy op runs the bot in the host);
//   - it plays on a pad (west, south, east), the device every player has (the game binds no keys: every host maps the
//     keyboard to pad 0, so a keyboard player is this pad player).
// It passes when the song is cleared (tests/beatsync-game.json newcomer.goal: the crowd never left) within maxSeconds.
//
// The CONTROL must fail: the same bot ignoring the cue (it presses a lane at random on a steady pulse of its own, as
// a player who cannot read the rivers would). A control that clears the song means the song clears itself.
//
//   node tests/beatsync-newcomer.mjs [--gpu gl|webgpu|both] [--seed N] [--no-control] [--song <index>] [--max-seconds N]
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { ROOT } from './lib/romdev.mjs';
import { LANE_BUTTON, SCREEN, enterSong, gpusOf, openBeatsync } from './lib/beatsync.mjs';

const argv = process.argv.slice(2);
const opt = (k, d) => (argv.includes('--' + k) ? argv[argv.indexOf('--' + k) + 1] : d);
const GPUS = gpusOf(argv);
const CFG = JSON.parse(readFileSync(join(ROOT, 'tests/beatsync-game.json'), 'utf8')).newcomer;
const HUMAN = { sigmaMs: 30, biasMs: 12, pressMs: 120, ...(CFG.human || {}) };
const OUT = join(ROOT, 'out/gate/beatsync-newcomer');
mkdirSync(OUT, { recursive: true });
const FRAME_MS = 1000 / 60;

const LOOK = ['song.ms', 'cue.lane', 'cue.ms', 'song.done', 'song.failed', 'game.screen', 'game.energy', 'notes.hit', 'notes.miss', 'notes.total'];

// The bot, as the source romdev's policy op runs (one look a note: the frames up to and through the press, then the
// next cue): its own seeded generator (mulberry32) and Gaussian timing error, the pad held for each note.
const BOT = `(f, t) => {
  if (!C.rand) {
    let a = C.seed >>> 0;
    C.rand = () => { a = (a + 0x6d2b79f5) >>> 0; let x = Math.imul(a ^ (a >>> 15), 1 | a); x ^= x + Math.imul(x ^ (x >>> 7), 61 | x); return ((x ^ (x >>> 14)) >>> 0) / 4294967296; };
  }
  const rand = C.rand, gauss = () => Math.sqrt(-2 * Math.log(1 - rand())) * Math.cos(2 * Math.PI * rand());
  const hold = (lane, frames) => ({ pads: [{ buttons: [C.LANE_BUTTON[lane]] }], frames });
  const idle = (frames) => ({ pads: [{ buttons: [] }], frames });
  const log = t.look ? [t.frame, f['song.ms'], f['cue.lane'], f['notes.hit'], f['notes.miss'], +f['game.energy'].toFixed(2)] : undefined;
  if (f['game.screen'] !== C.PLAY) return { stop: true, log };
  if (C.blind) return { segs: [idle(Math.round(26 + rand() * 4)), hold(Math.floor(rand() * 3), C.pressF)], log }; // its own steady pulse, a lane at random
  if (f['cue.lane'] < 0) return { segs: [idle(30)], log }; // nothing coming: the song plays out
  const lane = f['cue.lane'];
  const due = f['cue.ms'] - f['song.ms'] + C.biasMs + gauss() * C.sigmaMs;
  const wait = Math.max(0, Math.round(due / C.FRAME_MS) - 1);
  return { segs: [idle(wait), hold(lane, C.pressF), idle(2)], log };
}`;

async function play(gpu, seed, blind) {
  const r = await openBeatsync('beatsync', { gpu, tag: blind ? 'newcomer-control' : 'newcomer' });
  try {
    await enterSong(r, { song: +opt('song', CFG.song ?? 0), diff: CFG.difficulty ?? 0 }, LOOK);
    const t0 = r.now(), maxFrames = Math.round(+opt('max-seconds', CFG.maxSeconds || 240) * 60);
    const pressF = Math.max(2, Math.round(HUMAN.pressMs / FRAME_MS));
    const p = await r.plan(BOT, { fields: LOOK, maxFrames, stopWhen: { field: 'game.screen', equals: SCREEN.results },
      C: { seed, blind, pressF, biasMs: HUMAN.biasMs, sigmaMs: HUMAN.sigmaMs, FRAME_MS, LANE_BUTTON, PLAY: SCREEN.play } });
    const f = p.fields;
    const log = (p.logs || []).map((q) => q.log);
    log.push([p.framesRun, f['song.ms'], f['cue.lane'], f['notes.hit'], f['notes.miss'], +f['game.energy'].toFixed(2)]);
    const done = f['song.done'] === 1;
    if (!done) await r.shotTo(join(OUT, `${gpu}-pad-${blind ? 'control' : seed}-end.png`));
    return { done, secs: ((r.now() - t0) / 60).toFixed(1), hit: f['notes.hit'], miss: f['notes.miss'], total: f['notes.total'], failed: f['song.failed'], log };
  } finally {
    await r.close();
  }
}

let failed = 0;
const seed0 = +opt('seed', 1);
for (const gpu of GPUS) {
  {
    const res = await play(gpu, seed0, false);
    const tag = `newcomer (${gpu}, pad, Easy, seed ${seed0})`;
    writeFileSync(join(OUT, `${gpu}-pad-${seed0}.json`), JSON.stringify(res.log));
    if (res.done) console.log(`ok   ${tag}: cleared the song in ${res.secs} s, ${res.hit} hit, ${res.miss} missed of ${res.total}`);
    else { console.log(`FAIL ${tag}: not cleared (${res.failed ? 'the crowd left' : 'time ran out'}; ${res.hit} hit, ${res.miss} missed of ${res.total}); its trace: out/gate/beatsync-newcomer/${gpu}-pad-${seed0}.json`); failed++; }
  }
  if (!argv.includes('--no-control')) {
    const res = await play(gpu, seed0, true); // the cue-ignoring control
    if (res.done) { console.log(`FAIL newcomer control (${gpu}, cue ignored) cleared the song: the gate cannot tell a player who reads the rivers from one who does not`); failed++; }
    else console.log(`ok   newcomer control (${gpu}, cue ignored): did not clear the song, as it must (${res.failed ? 'the crowd left' : 'not finished'}, ${res.hit} hit, ${res.miss} missed)`);
  }
}
console.log(failed ? `beatsync-newcomer: ${failed} failed` : 'beatsync-newcomer: ok');
process.exit(failed ? 1 : 0);
