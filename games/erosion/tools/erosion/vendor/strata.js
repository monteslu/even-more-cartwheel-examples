import { ClampToEdgeWrapping, DataTexture, HalfFloatType, LinearFilter, LinearMipmapLinearFilter, RGBAFormat, RepeatWrapping, DataUtils } from 'three';
import { randomSeed } from './noise.js';

// The stratigraphic column: PERIOD metres of the sandstone's laminae, one
// upon the next, drawn at random as a dune's slip face lays them down, and
// repeated up the rock. They come in packets: a hand's breadth or three of
// fine ones, 7 to 16 mm each, the harder standing out between the softer;
// then as much again or more of nearly plain rock, laid in strata of a few
// centimetres. Kept as a strip of texels with its mipmaps, so that a wall
// seen from any distance shows the mean of what each pixel spans: in r how
// fast the surface stands out or falls back as the column rises (a slope),
// in g how light or dark the rock is, in b the pale lines, the cemented edges
// of some laminae, and in a how far it stands out (mm).
export const PERIOD = 5.12;
const TEXELS = 4096;

export function strata(seed = 41) {
  const random = randomSeed(seed), between = (a, b) => a + (b - a) * random();
  const height = new Float64Array(TEXELS), tone = new Float64Array(TEXELS), line = new Float64Array(TEXELS), at = s => ((Math.round(s / PERIOD * TEXELS) % TEXELS) + TEXELS) % TEXELS;
  let s = 0, fine = true;
  while (s < PERIOD) {
    const thick = fine ? between(.14, .6) : between(.05, .22), end = Math.min(PERIOD, s + thick), packetTone = between(-.5, .5), strength = fine ? between(.45, 1) : between(.15, .45);
    while (s < end) {
      const lamina = fine ? between(.006, .012) + .014 * random() ** 3 : between(.02, .07), top = Math.min(end, s + lamina), stands = (random() ** 1.5) * strength * (fine ? 2.8 : 1.8), shade = packetTone + between(-.6, .6) * strength;
      for (let i = at(s); i !== at(top) && i < TEXELS; i++) { height[i] = stands; tone[i] = shade; if (i + 1 >= TEXELS) break; }
      // Its edge: a groove, or a pale line, or neither.
      const edge = random();
      if (edge < (fine ? .42 : .2)) { const w = between(.0012, .0028), k = between(.35, 1); for (let d = -w; d <= w; d += PERIOD / TEXELS / 2) line[at(top + d)] = Math.max(line[at(top + d)], k * (1 - Math.abs(d) / w) ** .5); }
      else if (edge < (fine ? .74 : .46)) { const w = between(.0015, .004), deep = between(.6, 2) * strength; for (let d = -w; d <= w; d += PERIOD / TEXELS / 2) height[at(top + d)] -= deep * (1 - Math.abs(d) / w); }
      s = top;
    }
    fine = !fine;
  }
  // Eased over a couple of millimetres, as blown sand eases every corner.
  const ease = values => { let v = values; for (let pass = 0; pass < 3; pass++) v = v.map((x, i) => (v[(i + TEXELS - 1) % TEXELS] + 2 * x + v[(i + 1) % TEXELS]) / 4); return v; };
  // (The cemented edges stand out of the rock by a millimetre or so.)
  for (let i = 0; i < TEXELS; i++) height[i] += 1.1 * line[i];
  const h = ease(height), t = ease(tone);
  return { ...column('Strata', h, t, line), height: h, tone: t, line };
}

// The ribs: the same beds as the weather and the floods have etched them, a
// column of their own. Each is a hand's breadth or less, undercut at its foot
// and sloping back over the rest of it, as blown and washed sand leaves a bed
// harder than the one under it: so its top looks to the sky and its foot lies in
// its own shade, which is most of what the photographs' bedding is. In packets:
// close ones, 1 to 5 cm, then wide ones, with nearly plain rock between; most
// of them faint, one in seven cut deep (all alike, they combed the walls). (`stands`: how far a rib stands out, a share of
// its height; `foot`: the share of its height that is undercut.) In r their
// slope, in g how deep in a groove a point lies (0 to 1), in a how far it stands
// out (mm).
const RIBS = { stands: [.16, .38], foot: [.16, .32] };
export function ribs(seed = 67) {
  const random = randomSeed(seed), between = (a, b) => a + (b - a) * random(), height = new Float64Array(TEXELS), groove = new Float64Array(TEXELS), at = s => Math.min(TEXELS - 1, Math.round(s / PERIOD * TEXELS));
  let s = 0, kind = 0;
  while (s < PERIOD) {
    // Close, wide, plain.
    const thick = [between(.25, .8), between(.2, .5), between(.08, .25)][kind], end = Math.min(PERIOD, s + thick), strength = [between(.6, 1), between(.5, 1), between(.1, .3)][kind];
    while (s < end - .004) {
      const tall = [between(.009, .024) + .03 * random() ** 2.5, between(.035, .12), between(.05, .12)][kind], top = Math.min(end, s + tall), foot = between(...RIBS.foot), share = random() < .14 ? between(1.1, 1.5) : .2 + .75 * random() ** 1.6, out = Math.min(tall, .06) * 1000 * between(...RIBS.stands) * strength * share, a = at(s), b = at(top);
      for (let i = a; i < b; i++) {
        const x = (i + .5 - a) / (b - a), rise = Math.min(1, x / foot), back = Math.max(0, (x - foot) / (1 - foot));
        height[i] = out * rise * rise * (3 - 2 * rise) * (1 - back ** 1.6);
        groove[i] = strength * Math.min(1.2, share * 1.2) * Math.max(Math.max(0, 1 - x / (foot * .9)) ** 1.3, .55 * Math.max(0, (back - .72) / .28) ** 2);
      }
      s = top;
    }
    kind = (kind + 1 + (random() < .25 ? 1 : 0)) % 3;
  }
  const ease = values => { let v = values; for (let pass = 0; pass < 2; pass++) v = v.map((x, i) => (v[(i + TEXELS - 1) % TEXELS] + 2 * x + v[(i + 1) % TEXELS]) / 4); return v; };
  const h = ease(height), g = ease(groove);
  return { ...column('Ribs', h, g, new Float64Array(TEXELS)), height: h, groove: g };
}

// A column's strip of texels: the slope of `h` (mm), `g`, `b` and `h`.
function column(name, h, g, b) {
  // Level 0, and the mean of each two below it.
  let level = new Float64Array(TEXELS * 4);
  for (let i = 0; i < TEXELS; i++) {
    const step = PERIOD / TEXELS * 1000;
    level.set([(h[(i + 1) % TEXELS] - h[(i + TEXELS - 1) % TEXELS]) / (2 * step), g[i], b[i], h[i]], i * 4);
  }
  const half = values => Uint16Array.from(values, v => DataUtils.toHalfFloat(v)), mipmaps = [];
  for (let width = TEXELS; ; width /= 2) {
    mipmaps.push({ data: half(level), width, height: 1 });
    if (width === 1) break;
    const next = new Float64Array(width * 2);
    for (let i = 0; i < width / 2; i++) for (let k = 0; k < 4; k++) next[i * 4 + k] = (level[i * 8 + k] + level[i * 8 + 4 + k]) / 2;
    level = next;
  }
  const texture = new DataTexture(mipmaps[0].data, TEXELS, 1, RGBAFormat, HalfFloatType);
  Object.assign(texture, { mipmaps, generateMipmaps: false, wrapS: RepeatWrapping, wrapT: ClampToEdgeWrapping, magFilter: LinearFilter, minFilter: LinearMipmapLinearFilter, name, needsUpdate: true });
  return { texture, texels: TEXELS };
}
