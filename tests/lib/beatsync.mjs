// What beatsync's gates share: its songs (read from games/beatsync/songs/<id>/song.json, as the cart is built from
// them), the lane buttons (games/beatsync/project.cwproj input.*), the way to a song through the menus a player uses,
// and a romdev host with ranged input (one input sequence a span of play, returning the debug fields it was asked for:
// one request a look, never one a frame).
//
//   const r = await openBeatsync('beatsync', { gpu: 'gl' });
//   const f = await enterSong(r, { song: 0, diff: 2 }, ['song.ms']);
//   const { fields } = await r.run([{ pads: [{ buttons: ['west'] }], frames: 4 }], { fields: ['notes.hit'] });
import { readFileSync, readdirSync, existsSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { openCart, call, ROOT } from './romdev.mjs';

export const GAME = join(ROOT, 'games/beatsync');
export const LANE_BUTTON = ['west', 'south', 'east']; // kick, clap, bass: input.lane_* in project.cwproj
export const DIFFS = ['easy', 'medium', 'hard'];
export const SCREEN = { select: 1, diff: 2, play: 3, results: 4, calib: 5 }; // src/main.c SCR_*

/** every song the cart lists, in its order (CMakeLists.txt: songs/order.txt first, then the rest by name) */
export function songs() {
  const dir = join(GAME, 'songs');
  const found = readdirSync(dir).filter((d) => existsSync(join(dir, d, 'song.json'))).sort();
  const order = existsSync(join(dir, 'order.txt')) ? readFileSync(join(dir, 'order.txt'), 'utf8').split('\n').map((l) => l.trim()).filter((l) => l && !l.startsWith('#')) : [];
  const ids = [...order.filter((id) => found.includes(id)), ...found.filter((id) => !order.includes(id))];
  return ids.map((d) => JSON.parse(readFileSync(join(dir, d, 'song.json'), 'utf8')));
}

/** the song whose Hard chart has the most notes a second */
export function densest() {
  const all = songs();
  let best = 0;
  all.forEach((s, i) => { if (s.charts.hard.length / s.length_s > all[best].charts.hard.length / all[best].length_s) best = i; });
  return { index: best, song: all[best] };
}

const ports = (pads) => pads.map((p) => Object.fromEntries((p?.buttons || []).map((b) => [b, true])));

/** the repository's romdev host (tests/lib/romdev.mjs openCart) with ranged input and debug fields by name */
export async function openBeatsync(app, { gpu = 'gl', seed = 1, tag = '', load = {} } = {}) {
  const h = await openCart(app, { gpu, seed, load, tag: `beatsync-${tag || app}` });
  let extra = 0;
  return Object.assign(h, {
    /** frames run since the load (steps, sequences and debug requests) */
    now: () => h.frame + extra,
    async stepTo(frame) { const n = frame - (h.frame + extra); if (n > 0) await h.step(n); },
    /** debug fields as { name: value } */
    fields: () => h.state(),
    /** a range in ONE request: [{ pads: [{ buttons }], frames }, ...] held in turn (the pad only: the game binds no keys); with `fields` the values
     * after the last frame come back with it, and `stopWhen` ({ field, equals } or { field, atLeast }) ends the range
     * the frame the field gets there. Returns { fields, stopped, framesRun }. */
    async run(segments, { fields = null, stopWhen = null } = {}) {
      const steps = segments.filter((s) => s.frames > 0).map((s) => ({ input: { ports: ports(s.pads) }, frames: s.frames }));
      if (!steps.length) return { fields: fields ? await h.state() : null, stopped: false, framesRun: 0 };
      const total = steps.reduce((a, s) => a + s.frames, 0);
      const r = await call('input', { op: 'sequence', steps, ...(fields ? { fields } : {}), ...(stopWhen ? { stopWhen } : {}) }, h.session, { timeoutMs: 600000 + total * 3000 });
      if (fields && !r.fields) throw new Error('romdev returned no fields with the input sequence (romdev 0.155.0 or later)');
      extra += r.framesRun;
      return { fields: r.fields || null, stopped: r.stopped || false, framesRun: r.framesRun };
    },
    /** a reacting bot for a whole stretch in ONE request: romdev's input({op:'policy'}) (romdev 0.159.0 or later). `script`
     * is JS source of (fields, history, t) => ({ports, hold?, stop?, log?, result?}) run in romdev's sandbox (seeded rng(),
     * no clock); it is called with `fields` after each hold. Returns romdev's result {framesRun, looks, stopped, fields,
     * result, logs, shots}. */
    async policy({ script, fields, maxFrames, every = 1, stopWhen = null, seed = 1, shots = null, timeoutMs = 250 }) {
      const r = await call('input', { op: 'policy', script, fields, maxFrames, every, seed, timeoutMs, ...(stopWhen ? { stopWhen } : {}), ...(shots ? { shots } : {}) }, h.session, { timeoutMs: 600000 + maxFrames * 3000 });
      if (!r || typeof r.framesRun !== 'number') throw new Error(`romdev input({op:'policy'}) returned no run: ${JSON.stringify(r).slice(0, 300)}`);
      if (r.logsDropped) throw new Error(`romdev input({op:'policy'}) dropped ${r.logsDropped} log entries (1000 a run): log less`);
      extra += r.framesRun;
      return r;
    },
    /** a bot that plans in segments, for a whole stretch in ONE request (romdev's policy op): `decide` is JS source of
     * (f, t) => ({ segs: [{ pads: [{ buttons }], frames }, ...], log? }) or ({ stop: true, result? }), called with the
     * fields after the last plan's segments ran (as a loop of r.run(segs, { fields }) would see them, one look a plan);
     * `C` is handed to it as a constant. romdev's seeded rng() is there. Returns the policy result; a result with an
     * `error` throws. */
    async plan(decide, { fields, maxFrames, C = {}, stopWhen = null, seed = 1 }) {
      const script = `(() => {
  const C = ${JSON.stringify(C)};
  const decide = (${decide});
  const ports = (pads) => pads.map((p) => Object.fromEntries(((p && p.buttons) || []).map((b) => [b, true])));
  let q = [];
  return (f, h, t) => {
    let log;
    if (!q.length) {
      const d = decide(f, t);
      if (d.stop) return { stop: true, result: d.result, log: d.log };
      q = d.segs.filter((s) => s.frames > 0);
      if (!q.length) return { stop: true, result: { error: 'the plan at look ' + t.look + ' has no frames' } };
      log = d.log;
    }
    const s = q.shift();
    return { ports: ports(s.pads), hold: s.frames, log };
  };
})()`;
      const r = await h.policy({ script, fields, maxFrames, stopWhen, seed });
      if (r.result && r.result.error) throw new Error(r.result.error);
      return r;
    },
    /** any other romdev tool on this host */
    call: (tool, args, opts) => call(tool, args, h.session, opts),
    shotTo: (file) => h.shot(resolve(file)),
  });
}

/** a pad press for `frames`, then `gap` frames of nothing */
export const tap = (button, frames = 4, gap = 20) => [{ pads: [{ buttons: [button] }], frames }, { pads: [{ buttons: [] }], frames: gap }];

/** from the title to the first frame of a song's play, as a player does it on a pad: Play on the title, Start on the join
 * screen (one player), the song
 * (index `song` from the top of the list), the difficulty, accept. One romdev request in all (romdev's policy op: one
 * look a screen, as a player reads it); returns the fields after. */
export async function enterSong(r, { song = 0, diff = 0 }, fields) {
  const look = ['shell.screen', 'game.screen', 'song.index', 'song.pick', ...fields];
  const decide = `(f, t) => {
    const tap = (button, frames = 4, gap = 20) => [{ pads: [{ buttons: [button] }], frames }, { pads: [{ buttons: [] }], frames: gap }];
    if (t.look === 0) return { segs: [{ pads: [{ buttons: [] }], frames: 30 }] };
    if (C.tries++ >= 30) return { stop: true, result: { error: 'enterSong: did not reach the song in 30 presses' } };
    const shell = f['shell.screen'], scr = f['game.screen'];
    if (shell === 0) return { segs: [{ pads: [{ buttons: [] }], frames: 30 }] }; // loading
    if (shell === 1) return { segs: tap('south') }; // the title: Play
    if (shell === 2) return { segs: tap('start') }; // the join screen: Start plays alone
    if (shell !== 3) return { stop: true, result: { error: 'enterSong: the shell is on screen ' + shell } };
    if (scr === ${SCREEN.play}) return { stop: true };
    if (scr === ${SCREEN.select}) return { segs: f['song.index'] !== C.song ? tap(f['song.index'] < C.song ? 'down' : 'up') : tap('south') };
    if (scr === ${SCREEN.diff}) return { segs: f['song.pick'] !== C.diff ? tap(f['song.pick'] < C.diff ? 'down' : 'up') : tap('south', 4, 2) };
    return { stop: true, result: { error: 'enterSong: the game is on screen ' + scr } };
  }`;
  const p = await r.plan(decide, { fields: look, maxFrames: 31 * 30, C: { song, diff, tries: 0 } });
  if (p.stopped?.reason !== 'script') throw new Error(`enterSong: stopped by ${JSON.stringify(p.stopped)} before the song`);
  return p.fields;
}

/** the gpus a gate runs on: --gpu gl|webgpu|both (default both) */
export function gpusOf(argv) {
  const i = argv.indexOf('--gpu');
  return i >= 0 && argv[i + 1] !== 'both' ? [argv[i + 1]] : ['gl', 'webgpu'];
}
