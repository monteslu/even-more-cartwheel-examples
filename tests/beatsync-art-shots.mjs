// beatsync played on a pad through romdev, a song on each difficulty, for a look at every screen and for the launcher
// art (games/beatsync/tools/make-art.sh): the title, the song select, Late Night on Easy, Chicago Jack on Medium, Acid
// House Rave on Hard and Test Groove on Hard to its results. Each song is reached through the menus with presses and
// played from its chart: the song clock read once at the first frame of play, then every note pressed on its lane's
// button at the frame it is due, with a human's timing error (a 12 ms late bias, up to 30 ms either side: inside
// Good, mostly Perfect), all of it one input sequence. Loaded as a player's host runs it (no seed), at up to 1080p for screenshots and the requested size for the cover.
//   node tests/beatsync-art-shots.mjs <out dir> [--gpu gl|webgpu] [--size 3840x2160] [--shots medium,hard]
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { LANE_BUTTON, SCREEN, enterSong, songs, openBeatsync } from './lib/beatsync.mjs';

const argv = process.argv.slice(2);
const OUT = resolve(argv.find((a, i) => !a.startsWith('--') && !['--gpu', '--size', '--shots'].includes(argv[i - 1])) || 'out/gate/beatsync-art');
const opt = (k, d) => (argv.includes(`--${k}`) ? argv[argv.indexOf(`--${k}`) + 1] : d);
const gpu = opt('gpu', 'webgpu');
const [width, height] = opt('size', '3840x2160').split('x').map(Number);
mkdirSync(OUT, { recursive: true });
const SONGS = songs();
const FRAME_MS = 1000 / 60;

function rng(seed) {
  let a = seed >>> 0;
  return () => { a = (a + 0x6d2b79f5) >>> 0; let t = Math.imul(a ^ (a >>> 15), 1 | a); t ^= t + Math.imul(t ^ (t >>> 7), 61 | t); return ((t ^ (t >>> 14)) >>> 0) / 4294967296; };
}

async function open(app, full = false) {
  const preferredSize = full ? { width, height } : { width: Math.min(width, 1920), height: Math.min(height, 1080) };
  const r = await openBeatsync(app, { gpu, seed: null, tag: 'art', load: { preferredSize } });
  // The first loading frame only has engine fields. Wait for the shell before the input policy reads them.
  await r.step(12);
  return r;
}

/** play `song` on `diff` through the menus until the song clock reaches untilMs (or the results); returns the fields */
async function play(r, songIndex, diff, untilMs, seed, style) {
  const f0 = await enterSong(r, { song: songIndex, diff }, ['song.ms']);
  // Entering a song resets its style, so set the scene here and read the clock again after the command.
  if (style) await r.command('style ' + style);
  const m0 = style ? (await r.fields())['song.ms'] : f0['song.ms'], rand = rng(seed);
  const chart = SONGS[songIndex].charts[['easy', 'medium', 'hard'][diff]];
  const segs = [];
  let at = 0;
  for (const n of chart) {
    if (n.t * 1000 > untilMs) break;
    const jitter = 12 + (rand() + rand() + rand() - 1.5) * 20;
    const want = Math.round((n.t * 1000 + jitter - m0) / FRAME_MS);
    if (want - 1 > at) { segs.push({ pads: [{ buttons: [] }], frames: want - 1 - at }); at = want - 1; }
    segs.push({ pads: [{ buttons: [LANE_BUTTON[n.lane]] }], frames: 4 });
    at += 4;
  }
  const end = Math.round((untilMs - m0) / FRAME_MS);
  if (end > at) segs.push({ pads: [{ buttons: [] }], frames: end - at });
  const look = ['song.ms', 'game.screen', 'notes.perfect', 'notes.good', 'notes.miss', 'notes.total', 'game.score', 'song.done'];
  return (await r.run(segs, { fields: look, stopWhen: { field: 'game.screen', equals: SCREEN.results } })).fields;
}

const idx = (id) => SONGS.findIndex((s) => s.id === id);
const report = (name, f) => console.log(`${name}: ${JSON.stringify(f)}`);

// Re-render selected play shots after tuning a backdrop, keeping the rest of the capture set.
const selected = opt('shots', '').split(',').filter(Boolean);
// the title and the song select
if (!selected.length) {
  const r = await open('beatsync');
  try {
    await r.run([{ pads: [{ buttons: [] }], frames: 240 }]);
    await r.shot(join(OUT, 'title.png'));
    await r.run([{ pads: [{ buttons: ['south'] }], frames: 4 }, { pads: [{ buttons: [] }], frames: 30 }, { pads: [{ buttons: ['start'] }], frames: 4 }, { pads: [{ buttons: [] }], frames: 30 }, { pads: [{ buttons: ['down'] }], frames: 4 }, { pads: [{ buttons: [] }], frames: 30 }, { pads: [{ buttons: ['down'] }], frames: 4 }, { pads: [{ buttons: [] }], frames: 90 }]);
    await r.shot(join(OUT, 'select.png'));
  } finally { await r.close(); }
}
// a song on each difficulty, mid-song
for (const [name, id, diff, ms, style] of [
  ['easy', 'late-night', 0, 18000, 'neon'],
  ['medium', 'chicago-jack', 1, 21000, 'aurora'],
  ['hard', 'acid-house', 2, 24000, 'space'],
  ['hard2', 'filter-disco', 2, 25000, 'city'],
]) {
  if (selected.length && !selected.includes(name)) continue;
  const r = await open('beatsync', name === 'hard2');
  try {
    const f = await play(r, idx(id), diff, ms, diff + 1, style);
    report(`${name} (${id})`, f);
    await r.shot(join(OUT, `play-${name}.png`));
    await r.step(12);
    await r.shot(join(OUT, `motion-${name}.png`));
  } finally { await r.close(); }
}
// a whole song to its results
if (!selected.length || selected.includes('results')) {
  const r = await open('beatsync');
  try {
    const f = await play(r, idx('test-groove'), 2, SONGS[idx('test-groove')].length_s * 1000 + 8000, 7);
    await r.run([{ pads: [{ buttons: [] }], frames: 90 }]);
    report('results (test-groove, hard)', f);
    await r.shot(join(OUT, 'results.png'));
  } finally { await r.close(); }
}
