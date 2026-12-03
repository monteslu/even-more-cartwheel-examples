import { createNoise, clamp, smoothstep, mix } from './noise.js';

// The slot canyon, as functions of where you are along it. Pure arithmetic,
// shared by the geometry (canyon-geometry.js), the tour (viewer.js) and the
// tests.
//
//   t   metres along the canyon's centreline, a closed loop of LENGTH: the
//       canyon winds round and comes back to where it started, so the tour
//       never ends and never turns round. With walls 30 m high and the slot
//       turning every few metres, nobody inside can tell.
//   y   metres above the sand.
//   u   metres across, along the centreline's horizontal normal.
//
// At each (t, y) the slot is a gap from u = centre − left to centre + right.
// The centre wanders with height as well as along the canyon: the floods
// that cut it ran a different course at every level, so the slot twists as
// it rises, its walls lean and overhang, and the sky is a winding crack.
const TAU = Math.PI * 2;
const noise = createNoise(19);

// The centreline in plan: a radius with a few harmonics round the loop,
// resampled by arc length. Its tightest bend is about 9 m in radius (the
// tests check it), wider than the slot strays from it, so the wall grids
// never fold over themselves.
const R0 = 23, HARMONICS = [[2, .085, .4], [3, .085, 2.1], [4, .045, 4.4], [5, .03, 1.3], [7, .012, 5.2]];
const TABLE = 4096;
function polar(theta) {
  let r = R0;
  for (const [k, a, phase] of HARMONICS) r += R0 * a * Math.cos(k * theta + phase);
  return [r * Math.cos(theta), r * Math.sin(theta)];
}
const { LENGTH, CX, CZ } = (() => {
  const fine = 32768, xs = new Float64Array(fine + 1), zs = new Float64Array(fine + 1), s = new Float64Array(fine + 1);
  for (let i = 0; i <= fine; i++) { [xs[i], zs[i]] = polar(i / fine * TAU); if (i) s[i] = s[i - 1] + Math.hypot(xs[i] - xs[i - 1], zs[i] - zs[i - 1]); }
  const length = s[fine], cx = new Float64Array(TABLE), cz = new Float64Array(TABLE);
  for (let i = 0, j = 0; i < TABLE; i++) {
    const target = i / TABLE * length;
    while (s[j + 1] < target) j++;
    const f = (target - s[j]) / (s[j + 1] - s[j]);
    cx[i] = mix(xs[j], xs[j + 1], f); cz[i] = mix(zs[j], zs[j + 1], f);
  }
  return { LENGTH: length, CX: cx, CZ: cz };
})();
export { LENGTH };
export const wrap = t => t - Math.floor(t / LENGTH) * LENGTH;
// How far apart two places along the canyon are, the shorter way round.
export const apart = (a, b) => Math.abs(wrap(a - b + LENGTH / 2) - LENGTH / 2);

// The centreline at t: position, unit tangent and normal (the tangent turned
// a quarter left, seen from above).
export function centre(t, out = {}) {
  const f = wrap(t) / LENGTH * TABLE, i = Math.floor(f) % TABLE, j = (i + 1) % TABLE, a = f - Math.floor(f);
  const p = (i + TABLE - 1) % TABLE, q = (j + 1) % TABLE;
  out.x = mix(CX[i], CX[j], a); out.z = mix(CZ[i], CZ[j], a);
  // Central differences, blended: a tangent continuous across samples.
  const tx = mix(CX[j] - CX[p], CX[q] - CX[i], a), tz = mix(CZ[j] - CZ[p], CZ[q] - CZ[i], a), l = Math.hypot(tx, tz);
  out.tx = tx / l; out.tz = tz / l; out.nx = -out.tz; out.nz = out.tx;
  return out;
}

// The centreline's curvature at t, a metre: positive where it turns towards
// its normal (the left, +u).
const KAPPA = (() => {
  const k = new Float64Array(TABLE), a = {}, b = {}, step = LENGTH / TABLE * 8;
  for (let i = 0; i < TABLE; i++) {
    const t = i / TABLE * LENGTH; centre(t - step, a); centre(t + step, b);
    k[i] = ((b.tx - a.tx) * (a.nx + b.nx) + (b.tz - a.tz) * (a.nz + b.nz)) / 2 / (2 * step);
  }
  return k;
})();
export function curvature(t) { const f = wrap(t) / LENGTH * TABLE, i = Math.floor(f) % TABLE; return mix(KAPPA[i], KAPPA[(i + 1) % TABLE], f - Math.floor(f)); }

// The meshes' grid (canyon-geometry.js): columns every 14 cm along the
// canyon; rows 4.5 cm apart up to 5 m, where people look closely, spreading
// to 14 cm from 20 m up (at 20 cm the crests overhead, rounded over enough
// rows, went soft as cloth). The shapes are kept as soft as the grid can
// show.
export const GRID = { column: .14, fine: .045, coarse: .14, fineTop: 5, coarseFrom: 20 };
export function rowSpacing(y) {
  return y <= GRID.fineTop ? GRID.fine : y >= GRID.coarseFrom ? GRID.coarse : GRID.fine + (GRID.coarse - GRID.fine) * (y - GRID.fineTop) / (GRID.coarseFrom - GRID.fineTop);
}

// Noise round the loop: sampled on a cylinder whose circumference is the
// loop, so it repeats exactly; `ft` and `fy` are frequencies in cycles a
// metre along and up.
const RADIUS = LENGTH / TAU;
let _t = NaN, _cos = 0, _sin = 0;
export function loopNoise(t, y, ft, fy, seed) {
  if (t !== _t) { _t = t; _cos = Math.cos(t / RADIUS); _sin = Math.sin(t / RADIUS); }
  const r = RADIUS * ft;
  return noise(_cos * r + seed * 17.3, y * fy + seed * 5.1, _sin * r - seed * 11.7);
}

// Openings: stretches where the crack overhead opens to a metre or three
// and the slot stands straighter, a little shallower, so that the sky shows
// from the sand. 0 to 1.
export function opening(t) { return smoothstep(.3, .6, loopNoise(t, 0, 1 / 18, 0, 279)); }
// The canyon's depth, from the sand to the rim: about 26 to 35 m, as in
// Upper Antelope Canyon.
export function depth(t) { return 31 + 3.5 * loopNoise(t, 0, 1 / 40, 0, 1) - 2.5 * opening(t); }
// The rounded lip where the walls turn over into the plateau.
export function lipRadius(t) { return .9 + .45 * loopNoise(t, 0, 1 / 9, 0, 2); }

// Where light comes straight down to the floor. At midsummer noon the sun
// stands 76° up over northern Arizona; a beam reaches the sand only where
// the crack above opens over a straight run of the slot along the sun's
// line, the full 30 m down. At five sites, about half a minute's walk
// apart, the slot follows the beam's line instead of twisting (leaning with
// it), and the crack opens into a hole about a metre long where the beam
// enters, jogging from side to side along the rest of the straight run so that
// the light comes down as a beam and not a curtain. Sites are where the
// canyon runs most nearly towards or away from the sun, so that the beam
// slants along the slot (as in the photographs) more than across it.
export const SUN = { elevation: 76, azimuth: 168 };
export const sunDirection = (() => {
  const e = SUN.elevation * Math.PI / 180, a = SUN.azimuth * Math.PI / 180;
  // North is −z, east +x; the azimuth runs clockwise from north.
  return { x: Math.cos(e) * Math.sin(a), y: Math.sin(e), z: -Math.cos(e) * Math.cos(a) };
})();
const BEAM_REACH = 4.2, BEAM_COUNT = 5;
export const BEAMS = (() => {
  // The places where the canyon heads most nearly along the sun, best
  // first, at least 20 m apart.
  const c = {}, horizontal = Math.hypot(sunDirection.x, sunDirection.z), candidates = [], sites = [];
  for (let t = 0; t < LENGTH; t += .5) {
    centre(t, c);
    candidates.push({ t, along: Math.abs(sunDirection.x * c.tx + sunDirection.z * c.tz) / horizontal });
  }
  candidates.sort((a, b) => b.along - a.along);
  for (const { t, along } of candidates) {
    if (sites.length === BEAM_COUNT || along < .4) break;
    if (sites.every(s => apart(s.t, t) >= 20)) sites.push({ t });
  }
  sites.sort((a, b) => a.t - b.t);
  for (const site of sites) {
    // The beam's line: from a point on the floor up towards the sun. The
    // site is the middle of its run along the canyon; it lands half its
    // drift away, and half its sideways drift to the other side.
    centre(site.t, c);
    const H = depth(site.t), k = H / sunDirection.y;
    const along = (sunDirection.x * c.tx + sunDirection.z * c.tz) * k, across = (sunDirection.x * c.nx + sunDirection.z * c.nz) * k;
    site.floorT = wrap(site.t - along / 2);
    site.topT = wrap(site.t + along / 2);
    site.along = along; site.depth = H;
    // One or two smaller beams beside the main one, through holes of their
    // own a couple of metres along the same straight run.
    site.lines = [{ dt: 0, size: 1 }, ...(sites.indexOf(site) % 2 ? [{ dt: 1.4, size: .6 }] : [{ dt: 1.25, size: .55 }, { dt: -1.45, size: .5 }])];
    site.drift = Math.abs(along);
    centre(site.floorT, c);
    const u = .6 * loopNoise(site.floorT, 0, 1 / 12, 0, 3) - across / 2;
    site.x = c.x + c.nx * u; site.z = c.z + c.nz * u;
  }
  return sites;
})();
// How much the slot at (t, y) gives way to a beam, and how near the beam's
// own line it is (the hole it comes down through, open at every height).
function nearestBeam(t, y, out) {
  out.weight = 0; out.site = null; out.hole = 0; out.main = 0; out.clear = 0;
  for (const site of BEAMS) {
    const reach = site.drift / 2 + BEAM_REACH;
    const w = 1 - smoothstep(reach - 2.5, reach, apart(t, site.t));
    if (w > out.weight) { out.weight = w; out.site = site; }
    for (const { dt, size } of site.lines) {
      const onLine = wrap(site.floorT + dt + site.along * clamp(y / site.depth, 0, 1.1));
      const near = w * size * (1 - smoothstep(.2 * size, .2 + .55 * size, apart(t, onLine)));
      out.hole = Math.max(out.hole, near);
      // (How far the crack stands straight there: the main beam's wider.)
      const small = clamp((1 - size) * 2, 0, 1);
      out.clear = Math.max(out.clear, smoothstep(mix(.3, .75, small), mix(.85, 1, small), near / size));
      if (dt === 0) out.main = Math.max(out.main, near);
    }
  }
  return out;
}
const _b = {};
// The beam's sideways offset from the centreline at t, at height y.
function beamCentre(site, t, y) {
  const c = centre(t, _c), k = y / sunDirection.y;
  return (site.x + sunDirection.x * k - c.x) * c.nx + (site.z + sunDirection.z * k - c.z) * c.nz;
}
const _c = {};

// The slot at (t, y) as the floods found it: the centre of the gap and how
// far each wall stands from it. The floods then wear it (erosion.js): the
// ledges, and the bends' outer walls cut back, are theirs. `detail` scales
// the bowls; `coarse` rounds their edges off over that many times the
// view's mesh cells (the light bake's coarser grid, 3).
export function slot(t, y, out = {}, detail = 1, coarse = 1) {
  const H = depth(t), v = clamp(y / H, 0, 1), { weight: beam, site, hole, main, clear } = nearestBeam(t, y, _b);
  const open = opening(t) * (1 - beam);
  // The twist: broad meanders that drift with height, and tighter ones;
  // less of it with height where the slot opens (there the course is the
  // one of a level nearer 6 m, eased in along the opening: read at that
  // level outright, as at first, the walls swung a metre sideways within
  // half a metre at an opening's ends).
  const course = level => 1.9 * loopNoise(t, level, 1 / 12, 1 / 11, 3) + .75 * loopNoise(t, level, 1 / 5.5, 1 / 6, 4);
  // (And it wanders with height three quarters as fast as it might, or the
  // whole slot looked wrung.)
  const level = 6 + (y - 6) * .75, twist = open > 0 ? mix(course(level), course(6 + (y - 6) * .35), open) : course(level);
  // Over a beam's straight run the crack is open to the sky as everywhere, but
  // it jogs on its way up, to one side and then the other, farther than it is
  // wide, except at the beams' own holes: the sun, which comes straight down the
  // run, finds no way through but those. (A straight crack, however fine, let a
  // sheet of light down it, not a beam; and shut, as it was for a while, the walls
  // meeting under the rim, it was a slot no water could have cut.)
  const jog = beam * (1 - clear) * (smoothstep(...JOG.over, v) * (1 - smoothstep(...JOG.back, v)) * JOG.reach - smoothstep(...JOG.back, v) * JOG.reach * JOG.other);
  out.centre = (beam > 0 ? mix(twist, beamCentre(site, t, y), beam) : twist) + (jog && jog * FIN.side(site));
  // The width: a sandy corridor of 2 to 6 m narrowing to a crack of a few
  // decimetres at the rim, or a few metres at the openings, with chambers
  // where the floods swirled.
  const floor = 2.2 + .7 * loopNoise(t, 0, 1 / 17, 0, 6) + .55 * Math.max(0, loopNoise(t, 0, 1 / 7, 0, 7));
  // The beam's own hole: an aperture of 60 cm at the rim, and 20 cm of
  // clearance below it (any less and the smaller beams beside the main one are
  // cut off before they reach the sand: the tests count the rays that get
  // through).
  const top = mix(Math.max(CRACK, .24 + .22 * loopNoise(t, 0, 1 / 8, 0, 8)), mix(CRACK, .03, hole), beam) + open * (1.1 + .5 * loopNoise(t, 0, 1 / 6, 0, 12)) + hole * mix(.2, .3, smoothstep(H - 4, H - 1.5, y));
  const chamber = .7 * Math.max(0, loopNoise(t, y, 1 / 7, 1 / 6, 9)) * Math.pow(1 - v, .7);
  const half = top + (floor - top) * Math.pow(1 - v, 1.15) + chamber;
  // Each wall bulges a little on its own, in broad swells, and is hollowed
  // into the floods' bowls (below). The top few metres, weathered by rain and
  // wind rather than floods, are smoother: rounded, without edges.
  const weathered = 1 - smoothstep(H - 8, H - 3.5, y), kept = weathered * detail;
  const bulge = side => .12 * loopNoise(t, y, 1 / 6.5, 1 / 3, 10 + side) + bowls(t, y, side, coarse, out) * kept;
  // (Left in `out` with each wall's bowl depth, for what reads the same point
  // again: the mesh's field, canyon-geometry.js.)
  out.beam = beam; out.weathered = weathered;
  // (Calmer over a beam's straight run, and calmest where its light comes
  // down, or an arête would stand in it.)
  const calm = 1 - beam * .45 - hole * .35;
  let left = half + bulge(0) * calm, right = half + bulge(1) * calm;
  // Fins: from 3 to 12 m under the rim over each main beam (the smaller
  // ones beside it are left their full width), the rock juts 46 cm into the
  // edge of the beam's column in fins a metre and a half or so apart, all
  // from one side, the middle and the other edge left clear: the light
  // grazes them on its way down, and their faces, steep as they are, take
  // the sun at a quarter of its strength, twenty times the shade's light:
  // the white streaks across the upper fins in the photographs. Each
  // rounded, its underside swelling out over 40% of the spacing and its
  // top sloping back over the rest: up there the rows are 20 cm apart, and
  // a fin turned over in less (as a sawtooth was, in one row) showed in
  // silhouette as a row of teeth.
  if (main > 0 && coarse === 1) {
    const band = smoothstep(H - 12, H - 9.5, y) * (1 - smoothstep(H - 4.5, H - 3, y));
    if (band > 0) {
      // (Wavering along the canyon, not up it: that would squeeze some
      // fins into a row or two.)
      const phase = (y + .35 * loopNoise(t, 0, 1 / 2.5, 0, 60)) / FIN.period, k = Math.floor(phase), p = phase - k;
      const nose = smoothstep(0, FIN.swell, p) * smoothstep(1, FIN.swell, p);
      const reach = FIN.reach * band * main * nose * (.55 + .45 * hash1(k + 17));
      // (All from the one side of each beam, the other edge of its column
      // left clear all the way down.)
      if (FIN.side(site) < 0) left -= reach; else right -= reach;
    }
  }
  // Keep a gap: never closed, a hand's breadth or two at the rim at the least (the
  // floods cut it from up there down), and never narrower than 60 cm where
  // people walk.
  const gap = left + right, least = 2 * CRACK * .9 + .4 * smoothstep(.35, .05, v), pad = .12;
  if (gap < least + pad) {
    const want = least + pad * softplus((gap - least) / pad);
    left += (want - gap) / 2; right += (want - gap) / 2;
  }
  out.left = left; out.right = right;
  return out;
}
// The crack's half width at the rim where it is narrowest (m); and how it jogs
// over the beams' runs: how far (m; the other way, a share of that), and over
// what share of the depth it goes over and comes back.
const CRACK = .11, JOG = { reach: .6, other: .75, over: [.66, .84], back: [.87, .97] };
const FIN = { period: 1.5, swell: .4, reach: .46, side: site => (BEAMS.indexOf(site) % 2 ? 1 : -1) };
const softplus = x => x > 8 ? x : Math.log1p(Math.exp(x));

const hash1 = n => { const s = Math.sin(n * 127.1 + 311.7) * 43758.5453; return s - Math.floor(s); };
// The bedding's level at the point (x, y, z), m: the lamina it lies on, as
// a height (as materials.js's laminaField has it).
export function beddingLevel(x, y, z) {
  let w = x * LAMINA.tilt[0] + z * LAMINA.tilt[1];
  for (const [kx, kz, phase, amplitude] of LAMINA.warp) w += amplitude * Math.sin(x * kx + z * kz + phase);
  return y + w;
}
// Bowls: each wall is what the floods' eddies left of it: the union of the
// bowls they ground into the rock, tall and leaning, a few metres apart.
// Where two bowls meet the rock between them stands as an arête: the sharp
// steep fins that overlap down the photographs like the flats of a stage.
// And in the bowls, in patches, smaller and shallower ones, the flutes.
//
// A bowl is a paraboloid of sorts (to the power 2½, steeper towards its edge,
// and on one side than the other, `skew`), its middle jittered about a grid
// of cells, some deeper than others; the wall is the deepest of them at each
// point, so the edges are where two are as deep as one another. They lean and
// sweep along the canyon as they rise (`lean`) and up and down (`rise`).
// BOWL and FLUTE: how many round the loop, how tall their cells (m), the
// jitter (of a cell), the fall from a bowl's middle to a cell's width from it
// (m), how much deeper or shallower some are (m), the skew; lean and rise
// [cycles a metre along, up, seed, metres], and for the flutes the patches
// they show in [cycles along, up, seed]. `edge`: the difference in depth over
// which an edge is rounded (m; a couple of centimetres across on the rock,
// and on the bake's coarse mesh a decimetre).
export const BOWL = {
  along: 54, tall: 8, jitter: .85, fall: 4.3, depth: .45, skew: .34, mean: -.6, reach: .8,
  lean: [[1 / 15, 1 / 13, 70, 1.5], [1 / 4.5, 1 / 7, 72, .18], [1 / 1.7, 1 / 1.6, 76, .04], [1 / .7, 1 / .5, 78, .012]], rise: [1 / 9, 1 / 9, 74, .6], edge: [.03, .2], sharp: [.45, .95], soft: .3
};
export const FLUTE = { along: 108, tall: 3.2, jitter: .9, fall: .9, depth: .16, skew: .3, mean: -.12, sharp: [.35, .75], soft: .1, patches: [1 / 8, 1 / 5, 90] };
const UP_FROM = -2, UP_TO = 38;
function cells({ along, tall, jitter, depth, skew }, seed) {
  const from = Math.floor(UP_FROM / tall) - 1, rows = Math.ceil(UP_TO / tall) + 2 - from, data = new Float64Array(rows * along * 7);
  for (let n = 0; n < rows * along; n++) {
    const j = Math.floor(n / along) + from, i = n % along, h = k => hash1(n * 5.31 + seed * 1931 + k * 37.7), across = skew * (h(4) * 2 - 1), up = skew * (h(5) * 2 - 1);
    data.set([i + .5 + jitter * (h(1) - .5) + (j & 1) * .5, j + .5 + jitter * .7 * (h(2) - .5), depth * (h(3) * 2 - 1), 1 / (1 - across), 1 / (1 + across), 1 / (1 - up), 1 / (1 + up)], n * 7);
  }
  return { along, from, rows, data };
}
const BOWLS = [0, 1].map(side => cells(BOWL, side)), FLUTES = [0, 1].map(side => cells(FLUTE, side + 2));
// The deepest of a grid's bowls at (a, b), in its cells: its number, its
// depth there and the next deepest's, and how sharply the two meet (the
// difference of their slopes), in `out`.
function deepest({ along, from, rows, data }, { fall, tall }, a, b, out) {
  const ia = Math.floor(a), ib = Math.floor(b);
  let v = -Infinity, next = -Infinity, label = 0, ga = 0, gb = 0, na = 0, nb = 0;
  for (let j = Math.max(0, ib - 1 - from); j <= Math.min(rows - 1, ib + 1 - from); j++) for (let i = ia - 2; i <= ia + 2; i++) {
    const turn = Math.floor(i / along), n = j * along + i - turn * along, k = n * 7;
    let da = a - data[k] - turn * along, db = b - data[k + 1];
    const sa = da < 0 ? data[k + 3] : data[k + 4], sb = db < 0 ? data[k + 5] : data[k + 6];
    da *= sa; db *= sb;
    const r2 = da * da + db * db, root = Math.sqrt(Math.sqrt(r2)), value = data[k + 2] - fall * r2 * root;
    if (value > v) { next = v; na = ga; nb = gb; v = value; label = n; ga = root * da * sa; gb = root * db * sb; } else if (value > next) { next = value; na = root * da * sa; nb = root * db * sb; }
  }
  out.label = label; out.v = v; out.next = next;
  out.meet = 2.5 * fall * Math.hypot((ga - na) * along / LENGTH, (gb - nb) / tall);
}
// The bowl and the flute a point of a wall lies in (their numbers; 0 for the
// flute outside their patches), how deep each is there, and the next deepest.
const _bowl = { bowl: 0, v: 0, next: 0, flute: 0, flutes: 0, w: 0 }, _d = {};
export function bowlAt(t, y, side, out = _bowl) {
  let lean = 0;
  for (const [ft, fy, seed, metres] of BOWL.lean) lean += metres * loopNoise(t, y, ft, fy, seed + side);
  const [rt, ry, rs, rm] = BOWL.rise, along = (wrap(t) + lean) / LENGTH, up = y + rm * loopNoise(t, y, rt, ry, rs + side);
  deepest(BOWLS[side], BOWL, along * BOWL.along, up / BOWL.tall, _d);
  out.bowl = _d.label; out.v = _d.v; out.next = _d.next; out.meet = _d.meet;
  const [pt, py, ps] = FLUTE.patches;
  out.w = smoothstep(0, .45, loopNoise(t, y, pt, py, ps + side)); out.flute = 0; out.flutes = 0; out.fluteNext = -1;
  if (out.w > .12) { deepest(FLUTES[side], FLUTE, along * FLUTE.along, up / FLUTE.tall, _d); out.flute = _d.label + 1; out.flutes = _d.v; out.fluteNext = _d.next; out.fluteMeet = _d.meet; }
  return out;
}
// How far the bowls set a wall back at (t, y), m; no arête stands out into
// the slot much past `reach`. (How much deeper the bowl is there than the
// next, and which it is, are left in `out`, for the mesh and the material.)
const HELD = .56;
function bowls(t, y, side, coarse = 1, out = null) {
  const b = bowlAt(t, y, side), k = BOWL.edge[coarse === 1 ? 0 : 1] + BOWL.soft * (1 - smoothstep(...BOWL.sharp, b.meet)), e = b.v - b.next, h = Math.max(0, 1 - e / k);
  if (out) { (out.v ??= [0, 0])[side] = b.v; (out.bowl ??= [0, 0])[side] = b.bowl; (out.flute ??= [0, 0])[side] = b.flute; }
  // (Less of it where people walk.)
  // (And less the farther out it would stand, by a logarithm, so that its tip
  // keeps some slope on either side: held to the reach outright, as at first, the
  // tips were shaved flat, and the bowls' boundary, where the light changes, lay
  // along the middle of the flat: a ribbon down the fin's edge.)
  const reach = mix(.42, BOWL.reach, smoothstep(2, 5, y)), deep = b.v + k * h * h / 4 - BOWL.mean, from = reach * HELD, held = deep < -from ? -from * (1 + Math.log(-deep / from)) : deep;
  if (b.w <= .12) return held;
  const g = b.flutes - b.fluteNext, kf = .012 + FLUTE.soft * (1 - smoothstep(...FLUTE.sharp, b.fluteMeet)), hf = Math.max(0, 1 - g / kf);
  return held + (b.flutes + kf * hf * hf / 4 - FLUTE.mean) * (b.w - .12);
}
// Hooks: where the rock stands out into the slot it leans over, downstream,
// up or down (`turns` round the compass of the wall, by a slow noise), so the
// fins curl into lips and shelves with hollows behind and under them. Each
// point is slid along the wall by how far it stands out from it: a shear of
// the rock, which folds it without its meeting itself. Not where people walk
// (from `from` to `to`, m, it comes in), nor round the beams, nor high up
// (there the walls lean and twist so much that the folds met). `known`: slot()'s
// output at (t, y), if it is to hand.
export const HOOK = { slide: .12, turns: [1 / 13, 1 / 8, 94, 1.1], from: 2.4, to: 5 };
export function hooked(t, y, side, out = [0, 0], known = null) {
  const beam = known ? known.beam : nearestBeam(t, y, _w).weight, stands = BOWL.mean - (known ? known.v[side] : bowlAt(t, y, side).v);
  const [ft, fy, seed, turns] = HOOK.turns, angle = turns * Math.PI * loopNoise(t, y, ft, fy, seed + side) - Math.PI * .35;
  const slide = HOOK.slide * Math.min(stands, 1.1) * smoothstep(HOOK.from, HOOK.to, y) * (1 - smoothstep(13, 19, y)) * (1 - smoothstep(0, .35, beam));
  out[0] = slide * Math.cos(angle); out[1] = slide * Math.sin(angle);
  return out;
}
// How far back an arête is broken at (t, y), m: here and there a flake a hand
// or two long has come off it, where it stands sharpest.
export function chipped(t, y, side, meet) {
  const n = loopNoise(t, y, 1 / .8, 1 / .55, 80 + side) + .5 * loopNoise(t, y, 1 / .31, 1 / .24, 82 + side);
  return CHIP * smoothstep(.35, .75, n) * smoothstep(.8, 1.4, meet) * smoothstep(-.1, .4, loopNoise(t, y, 1 / 6, 1 / 4, 84 + side));
}
const CHIP = .055;
// How much of its bowls a wall keeps at (t, y): none in the weathered top
// few metres, a little over half over a beam's straight run (as slot() has
// it: calmer there, but sculpted as the walls round the beams in the
// photographs are). `known`: slot()'s output at (t, y), if it is to hand.
export function bowlWeight(t, y, known = null) {
  if (known) return known.weathered * (1 - known.beam * .45);
  const H = depth(t), { weight: beam } = nearestBeam(t, y, _w);
  return (1 - smoothstep(H - 8, H - 3.5, y)) * (1 - beam * .45);
}
const _w = {};

// How deep the floods stand over the sand (m): `least`, and up to `range` more,
// the more the rarer (`least` + `range` × a random number squared; erosion.js
// runs them). So floods reach a height y in 1 − √((y − least) / range) of them:
// always a little over head height, half of them 4 m, none 9.5.
export const FLOOD = { least: 2.5, range: 7 };
// The bedding: the sandstone's laminae, a centimetre or few apart, in sets a
// metre or three thick, as dunes left them one over another: the laminae of a
// set all parallel, dipping the way its dune's slip face did, and cut off at
// its top by the next set, which lies on them at another angle. The surfaces
// the sets part along are tilted (`tilt`, by 9 degrees), gently warped, and not
// quite parallel to one another: the photographs' long slanting lines, where the
// rock overhangs and its shade lies. Not level with the sand anywhere for long,
// and not parallel from set to set. (As one stack of parallel laminae, as it was
// for a while, the walls were ruled like paper from end to end. And drawn the
// other way, each lamina flattening out on to its set's base, they crowded and
// fanned: planes, cut off clean, is what the photographs have.)
// `warp`: the stack's surface, [kx, kz (radians a metre), phase, amplitude
// (m)], the long waves tilting it, the shorter ones rippling it. `bedHeight`: a
// set's thickness, on average (m).
export const LAMINA = {
  bedHeight: 2.2, tilt: [.13, -.1],
  warp: [[.052, .021, .9, 2], [-.013, .061, 2.1, 1.5], [.12, .09, .3, .4], [-.17, .21, 1.3, .18], [.43, -.31, 4.1, .05]]
};
// The sets, from number SETS.from up: how far off its place in the stack each
// one's base lies (of a set's thickness), how the base undulates (radians a
// metre, phase), which way and how steeply its laminae dip from it (their slope
// along x and z), where its column of laminae starts, whether a seam lies under
// it, and how red it is. `swell`, `ripple`: how far the bases undulate (m).
// Most dip the one way, as the wind blew, give or take; about half steeply, up
// to 20 degrees from the stack, the rest less.
export const SETS = { from: -12, swell: .24, ripple: .018, list: Array.from({ length: 40 }, (_, n) => {
  const h = k => hash1(n * 7.13 + k * 31.9 + 5), way = .7 + 1.7 * (h(1) - .5), dip = h(2) < (n % 2 ? .8 : .2) ? .24 + .14 * h(3) : .02 + .1 * h(3), red = h(8);
  return { offset: .44 * (h(4) - .5), wave: [.1 + .12 * h(5), .16 * (h(6) - .5), h(7) * TAU], dip: [dip * Math.cos(way), dip * Math.sin(way)], shift: h(9) * 40, red: red < .34 ? .4 + .65 * red : red < .55 ? .3 * (red - .34) / .21 : 0, tone: h(10) };
}) };
const setOf = i => SETS.list[Math.max(0, Math.min(SETS.list.length - 1, i - SETS.from))];
// The level (beddingLevel()) of the base of set i over a point.
export function setBase(i, x, z) {
  const { offset, wave } = setOf(i);
  return LAMINA.bedHeight * (i + offset) + SETS.swell * Math.sin(x * wave[0] + z * wave[1] + wave[2]) + SETS.ripple * Math.sin(x * 2.1 - z * 1.7 + i * 3.1);
}
// The set at a point: its number, how far the point is above its base and below
// its top (m, up), and the level of the lamina it lies on.
export function setAt(x, y, z, out = {}) {
  const ell = beddingLevel(x, y, z), i = Math.floor(ell / LAMINA.bedHeight), k = ell < setBase(i, x, z) ? i - 1 : ell >= setBase(i + 1, x, z) ? i + 1 : i, { dip, shift } = setOf(k);
  out.set = k; out.above = ell - setBase(k, x, z); out.under = setBase(k + 1, x, z) - ell;
  out.lamina = ell + dip[0] * x + dip[1] * z + shift;
  return out;
}
// How hard the rock is at a point, 0 to 1, from its bedding (the lamina
// field of materials.js, on the CPU): each bed cemented more or less than
// the next; the laminae at a bed's base the hardest of it; and groups of
// laminae a third of a metre or so thick harder and softer in turn. The
// floods of erosion.js wear the soft rock back faster, and leave the hard
// standing, all along the laminae. Each change eased over three of the
// mesh's rows at least (GRID: 13 cm at the foot of the walls, 42 cm
// overhead), and the groups of laminae left out where the rows are too far
// apart to show them: the floods would cut every step the hardness takes,
// and a step within a row stood out as a tooth a row tall.
// And under the hard base of some beds a seam, a hand or so of silty rock the
// floods take fastest (SEAM): they cut a notch there, the bed above left
// standing over it. It is the line that runs the length of the photographs'
// walls, at about the height of a head.
// (`weak`: how much softer; its height, m; what its lip and foot ease over, in
// rows as the rest does, threes of them; `crack`: how far below the bed's base
// it parts, m.)
export const SEAM = { share: .42, weak: .4, height: .42, lip: 1.35, foot: 1.65, crack: .3 };
const band = x => { const i = Math.floor(x), f = x - i, a = hash1(i), b = hash1(i + 1); return a + (b - a) * f * f * (3 - 2 * f); };
// Whether there is a seam under the base of a bed, and how much of one at a
// point (0 to 1).
export const seamUnder = bed => hash1(bed * 2.3 + 7) < SEAM.share;
const _set = {};
export function seam(x, y, z) {
  const { set, above, under } = setAt(x, y, z, _set), ease = 3 * rowSpacing(y), over = under < above, off = over ? -under : above;
  if (!seamUnder(over ? set + 1 : set)) return 0;
  return smoothstep(-ease - SEAM.height, -ease - SEAM.height + SEAM.foot * ease, off) * (1 - smoothstep(-ease * (1 + SEAM.lip), -ease, off)) * (1 - smoothstep(.06, .12, rowSpacing(y)));
}
export function hardness(x, y, z) {
  const { set, above, under, lamina } = setAt(x, y, z, _set), ease = 3 * rowSpacing(y), cement = i => hash1(i * 1.7 + 3);
  // Each set's cement, eased across the surface it meets the nearest one at
  // (`off`: how far above that).
  const over = under < above, off = over ? -under : above, nearest = over ? set + 1 : set;
  const bed = mix(cement(nearest - 1), cement(nearest), smoothstep(-ease / 2, ease / 2, off));
  // The hard base: from the surface up 30 cm.
  const base = smoothstep(-ease, 0, off) * (1 - smoothstep(.05, .3 + ease, off));
  // (The groups of laminae, which lie with the laminae, give out towards it.)
  const close = 1 - smoothstep(.06, .12, rowSpacing(y)), groups = .5 + (band(lamina / .35) - .5) * close * smoothstep(0, ease, Math.abs(off));
  return .4 * bed + .25 * base + .35 * groups - SEAM.weak * seam(x, y, z);
}
// The sand: nearly level, banked against the walls, a little higher and
// lower along the canyon.
export function floorHeight(t, u, s = slot(t, 0, _s)) {
  const toWall = Math.min(u - (s.centre - s.left), s.centre + s.right - u);
  const bank = .3 * (1 - smoothstep(0, .7, toWall));
  return .35 * loopNoise(t, 0, 1 / 30, 0, 20) + .05 * loopNoise(t, u, .9, .9, 22) + bank;
}
const _s = {};

// The walking line: the middle of the slot at eye height, smoothed along the
// canyon, for the tour (viewer.js).
export function walkingCentre(t) {
  let sum = 0, weight = 0;
  for (let d = -2; d <= 2; d += .5) {
    const w = Math.exp(-.5 * (d / 1.1) ** 2), s = slot(t + d, 1.4, _s);
    sum += (s.centre + (s.right - s.left) / 2) * w; weight += w;
  }
  return sum / weight;
}
