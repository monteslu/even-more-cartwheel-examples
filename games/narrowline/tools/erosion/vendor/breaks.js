import { FLOOD, GRID, LAMINA, LENGTH, centre, loopNoise, rowSpacing, seamUnder, setAt, setBase } from './canyon.js';
import { clamp, mix, smoothstep } from './noise.js';

// The rock's broken edges. Sandstone parts along the surfaces its sets of
// laminae meet at, and where the rock under one is gone the set over it breaks
// off sharp: the shelves that run the length of the photographs' walls.
//
// Two kinds: a lip, the rock under a parting set back, most right under it and
// less down to nothing (an overhang, dark beneath); and, here and there, a
// bench, the rock over one set back (a step, its top to the sky). Each swells
// and dwindles along its length. Two sets that meet by different amounts make a
// sharp edge, which the mesh follows (canyon-geometry.js).
//
// (They are shallow, a few centimetres, and gone at the fins' edges: twice or
// three times as deep, and all the way round, as at first, with blocks of the
// rock fallen out between its joints, the walls looked smashed.)
//
// BREAK: how deep the shelves are, at the least and the most, at the seams and
// at the other partings (m), and how far they reach; the share that are
// benches; the heights between which the mesh grows too coarse for them; the
// least set-back that shows; and what is taken off these, so that they end.
export const BREAK = { seam: [.022, .056], plain: [.022, .06], reach: [.35, .8], benches: .2, fade: [11, 16], least: .004, thin: .005 };
const hash = n => { const s = Math.sin(n * 127.1 + 311.7) * 43758.5453; return s - Math.floor(s); };
// A place in the stack: the number of the set, and how far up it, 0 to 1, so
// that the surfaces are whole numbers wherever they undulate to.
const _s = {}, _c = {};
export function stackPlace(x, y, z) {
  const { set, above, under } = setAt(x, y, z, _s);
  return set + above / Math.max(1e-6, above + under);
}
// A parting's shelf along a wall, column by column: how far back it stands,
// whether it is a lip, and how far down or up it reaches. (Its height there: a
// step inside the wall.)
const FROM = -16, STEPS = Math.ceil(LENGTH / GRID.column), shelves = [0, 1].map(side => {
  const list = [];
  return i => list[i - FROM] ??= make(side, i);
});
function make(side, i) {
  const seam = seamUnder(i), h = k => hash(i * 9.7 + side * 61 + k * 23.3), depth = new Float32Array(STEPS + 1);
  for (let k = 0; k <= STEPS; k++) {
    const t = (k % STEPS) / STEPS * LENGTH;
    centre(t, _c);
    const u = side ? 1.2 : -1.2, x = _c.x + _c.nx * u, z = _c.z + _c.nz * u, y = setBase(i, x, z) - levelOf(x, z);
    if (y < .25 || y > BREAK.fade[1]) continue;
    const shown = 1 - smoothstep(...BREAK.fade, y), weathered = Math.sqrt(clamp((y - FLOOD.least) / FLOOD.range, 0, 1));
    if (seam) depth[k] = mix(...BREAK.seam, .5 + loopNoise(t, i, 1 / 2.5, 1, 151 + side)) * smoothstep(-.5, -.12, loopNoise(t, i, 1 / 6, 1, 153 + side)) * shown * (1 - smoothstep(.07, .11, rowSpacing(y)));
    else depth[k] = Math.max(0, mix(...BREAK.plain, h(3)) * smoothstep(-.45, .15, loopNoise(t, i * 3.7, 1 / 5, 1, 155 + side)) * shown * (.45 + .55 * weathered) - BREAK.thin);
  }
  return { lip: seam || h(1) > BREAK.benches, reach: (seam ? .55 : mix(...BREAK.reach, h(2))) / LAMINA.bedHeight, depth, any: depth.some(v => v > 0) };
}
const levelOf = (x, z) => { setAt(x, 0, z, _s); return setBase(_s.set, x, z) + _s.above; };
const along = (depth, t) => { const f = (t / LENGTH - Math.floor(t / LENGTH)) * STEPS, k = Math.min(STEPS - 1, Math.floor(f)); return depth[k] + (depth[k + 1] - depth[k]) * (f - k); };

// The set at a place in the stack, as a number from 1.
export const setNumber = place => Math.floor(place) - FROM + 1;
// How far a point of a wall, of a set, at a place in the stack, is set back, m:
// by the lip over it and the bench under it.
export function setBack(side, number, t, place) {
  const i = number - 1 + FROM, over = shelves[side](i + 1), on = shelves[side](i);
  let back = 0;
  if (over.any && over.lip) { const off = (i + 1 - place) / over.reach; if (off < 1) back += along(over.depth, t) * (1 - clamp(off, 0, 1)) ** 2; }
  if (on.any && !on.lip) { const off = (place - i) / on.reach; if (off < 1) back += along(on.depth, t) * (1 - clamp(off, 0, 1)) ** 2; }
  return back;
}
