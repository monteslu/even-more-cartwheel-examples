// Erosion's courses: the ground the game lays in each canyon (ours, MIT; the canyon round it is mrdoob's, grown from
// the course's seed by build-course.mjs). The slot's floor of his canyon is nearly level; a course's floor rises and
// falls along it, banks in the tight bends, is cut by sinkholes and trenches, kicks up into lips the ball leaves the
// ground from, lies smooth and wet in quicksand and polished in the flood chutes. All of it is the sand's own surface
// (canyon.js floorHeight() in the course's copy of his files, so the walls, the floods, the bake's bounce light and the
// stones all meet the new floor), plus a table the cart reads for what the sand alone cannot say (where a fall is,
// where the quicksand drags, where the chutes speed the ball, where the rock falls from).
//
// Places are in metres round the course from its start line (d: the cart's start line is the walk's camera at time
// 0, 4 m back from the walk's ball at its START, viewer.js), and across the floor in metres from the middle of the room
// the slot has at the floor's height (w, + to the canyon's left, its normal).
//
//   profile   the floor's height (m over his sand) at places round the loop, eased between (a smoothstep each span)
//   pit       a sinkhole: d, w, r (its rim's radius), depth (m under the floor round it)
//   trench    a gap across the floor between d0 and d1 but for a ledge along one wall: side (+1 the left wall, -1
//             the right), ledge (its width, m), depth
//   kicker    a lip the ball leaves the ground from: the ramp up over `len` m to `h` over the floor at d, then the
//             floor falling away by h + drop over `fall` m (a slip face, at the sand's own angle at most)
//   quick     quicksand: d, w, r
//   chute     a channel the floods polished, from d0 to d1, `width` m wide, `deep` m deep at its middle
//   bank      the outside of a bend raised `h` m against its wall between d0 and d1 (a banked bowl)
//   rock      a rockfall: rocks let go from the rim over (d, w), each landing within r of it, one every `every` s
//             while the ball is within 18 m
export const COURSES = {
  // (every course keeps the floor level and clear within 5 m of where each beam of sun lands: a slope there turns the
  // pool of sun towards the camera and the metering darkens the whole slot round it; and its floor down where the crack
  // opens overhead: raised there, the sand came up into the sun in pools that blew out to white)
  // Ember Slot: each thing once, wide and plain, in the order a newcomer meets them
  303: {
    profile: [[0, 0], [22.5, 0], [25.5, 1.2], [27.5, 1.2], [30, 0], [31, 0], [34, 1.1], [44, 1.1], [48, 0], [60, 0], [63, -.6], [67, -.6],
      [70, 0], [80.5, 0], [84.5, 1.8], [86, 1.8], [96.5, 0]],
    features: [
      { kind: 'pit', d: 39.5, w: -1, r: 1.1, depth: 2.1 },
      { kind: 'chute', d0: 86.4, d1: 96.5, width: .9, deep: .24 },
      { kind: 'kicker', d: 101.5, len: 2.4, h: .55, drop: .6, fall: 3.2 },
      { kind: 'quick', d: 113, w: .6, r: 1.2 },
      { kind: 'rock', d: 132, w: 0, r: 1.2, every: 3.2 },
      { kind: 'bank', d0: 133, d1: 139.5, h: .7 },
    ],
  },
  // Copper Narrows: more of each, closer together, a climb that needs a run at it, a trench with a ledge or a jump
  808: {
    profile: [[0, 0], [67, 0], [70, 1.5], [71.5, 1.5], [75, 0], [86, 0], [89, 1.8], [89.5, 1.8],
      [100.5, 0], [125, 0], [127.5, 1.6], [134.5, 1.6], [136.8, 0]],
    features: [
      { kind: 'quick', d: 7, w: .6, r: 1.1 },
      { kind: 'bank', d0: 21, d1: 29, h: .6 },
      { kind: 'rock', d: 25, w: -.3, r: 1.1, every: 2.6 },
      { kind: 'pit', d: 36, w: .7, r: 1.15, depth: 1.3 },
      { kind: 'pit', d: 41.5, w: -.7, r: 1.15, depth: 1.3 },
      { kind: 'kicker', d: 48.5, len: 2.3, h: .5, drop: .5, fall: 3 },
      { kind: 'chute', d0: 89.8, d1: 100.5, width: .85, deep: .24 },
      { kind: 'rock', d: 102.5, w: .4, r: 1.1, every: 2.6 },
      { kind: 'kicker', d: 131.4, len: 1.4, h: .58, drop: 0, fall: .1, across: [-1, .25] },
      { kind: 'trench', d0: 131.65, d1: 133.25, side: 1, ledge: 1.8, depth: 2 },
    ],
  },
  // Saltlight Gorge: the hardest: rockfall in a run, a narrow ledge, a long chute into a jump, quicksand in a pair
  777: {
    profile: [[0, 0], [61, 0], [64, 2], [66, 2], [77.5, 0], [105, 0], [107.5, 1.3], [116.5, 1.3],
      [119, 0], [131.5, 0], [134.5, .9], [139.5, .9], [141, 0]],
    features: [
      { kind: 'rock', d: 22, w: .5, r: 1.1, every: 2.3 },
      { kind: 'rock', d: 26, w: -.5, r: 1.1, every: 2.3 },
      { kind: 'kicker', d: 44.4, len: 1.4, h: .58, drop: 0, fall: .1, across: [-.25, 1] },
      { kind: 'trench', d0: 44.65, d1: 46.25, side: -1, ledge: 1.6, depth: 1.25 },
      { kind: 'chute', d0: 66.4, d1: 77.5, width: .85, deep: .24 },
      { kind: 'kicker', d: 79.5, len: 2.4, h: .6, drop: .6, fall: 3.4 },
      { kind: 'quick', d: 96, w: .65, r: 1.1 },
      { kind: 'quick', d: 99.3, w: -.65, r: 1.1 },
      { kind: 'pit', d: 110.5, w: -.75, r: 1.1, depth: 2 },
      { kind: 'trench', d0: 112.8, d1: 115.8, side: 1, ledge: 2.05, depth: 2 },
      { kind: 'rock', d: 103, w: 0, r: 1.2, every: 2.2 },
      { kind: 'pit', d: 137.5, w: -.7, r: 1, depth: 1.8 },
    ],
  },
};

// the cart's table of the ground's features: kind, t, u, then five numbers of the kind's own
export const KIND = { pit: 1, trench: 2, kicker: 3, quick: 4, chute: 5, bank: 6, rock: 7 };

const smooth = (a, b, x) => { const f = Math.min(1, Math.max(0, (x - a) / (b - a))); return f * f * (3 - 2 * f); };

/** The course's ground for a canyon (K: canyon.js's LENGTH, wrap, apart, slot, curvature and START). */
export function courseGround(seed, K) {
  const course = COURSES[seed];
  const { LENGTH, wrap, slot, curvature } = K;
  // (the cart's start line: the walk's camera at time 0, WALK.behind back from START)
  const origin = wrap(K.START - 4);
  const dOf = t => wrap(t - origin), tOf = d => wrap(origin + d);
  // the signed distance along from a to b, the shorter way round
  const along = (a, b) => { const x = wrap(b - a + LENGTH / 2) - LENGTH / 2; return x; };
  if (!course) return { ground: (t, u, ripple = 0) => ripple, bare: () => true, lift: () => 0, toWall: (t, u, s) => Math.min(u - (s.centre - s.left), s.centre + s.right - u), sandSpan: (t, a, b) => [a, b], keepOff: (t, u) => u, base: () => 0, origin, dOf, tOf, features: [], avoid: [], table: new Float32Array(0) };
  const P = course.profile;
  function base(d) {
    d = ((d % LENGTH) + LENGTH) % LENGTH;
    for (let i = 0; i < P.length; i++) {
      const [d0, h0] = P[i], [d1, h1] = i + 1 < P.length ? P[i + 1] : [LENGTH + P[0][0], P[0][1]];
      if (d >= d0 && d < d1) return h0 + (h1 - h0) * smooth(d0, d1, d);
    }
    return P[0][1];
  }
  // the middle of the room the slot has at the floor's height, and its half width, every 5 cm (lazily: slot() is dear)
  const STEP = .05, N = Math.round(LENGTH / STEP), mid = new Float32Array(N), half = new Float32Array(N), known = new Uint8Array(N), _s = {};
  const room = t => {
    const i = Math.round(wrap(t) / STEP) % N;
    if (!known[i]) {
      const tt = i * STEP, lift = Math.max(0, base(dOf(tt))) + .3;
      slot(tt, lift, _s);
      mid[i] = _s.centre + (_s.right - _s.left) / 2; half[i] = (_s.left + _s.right) / 2; known[i] = 1;
    }
    return i;
  };
  const feats = course.features.map(f => ({ ...f }));
  for (const f of feats) {
    const dm = f.d ?? (f.d0 + f.d1) / 2;
    f.t = tOf(dm);
    const i = room(f.t);
    f.mid = mid[i]; f.half = half[i];
    f.u = f.mid + (f.w ?? 0);
    if (f.d0 !== undefined) { f.t0 = tOf(f.d0); f.t1 = tOf(f.d1); }
    // (the bend's outside: away from where it turns, canyon.js curvature() + towards +u)
    if (f.kind === 'bank') { let k = 0; for (let d = f.d0; d <= f.d1; d += .5) k += curvature(tOf(d)); f.outer = k > 0 ? -1 : 1; }
  }
  // the ground's height over his sand at (t, u), and how much of his ripple it keeps
  function features(t, u, out) {
    let h = 0, calm = 1;
    const i = room(t), m = mid[i], hw = half[i], du = u - m;
    for (const f of feats) {
      if (f.kind === 'pit') {
        const a = along(f.t, t);
        if (Math.abs(a) > f.r + .6) continue;
        const r = Math.hypot(a, u - f.u);
        // a pothole: a lip raised a little, steep sides, a wide floor; the sand calm across it
        h += .08 * Math.exp(-(((r - f.r) / .22) ** 2)) - f.depth * (1 - smooth(f.r * .62, f.r, r));
        calm = Math.min(calm, smooth(f.r * .8, f.r + .4, r));
      } else if (f.kind === 'trench') {
        const a0 = along(f.t0, t), a1 = along(t, f.t1);
        if (a0 < -.6 || a1 < -.6) continue;
        // (the gap: from the ledge's edge, hw - ledge from the middle on the side's side, to the other wall; its ends and
        // its edge steep, a lip along them)
        // (the ledge's edge sharp, the ground falling away only past it: the ledge level to its very lip)
        const edge = hw - f.ledge, s = f.side * du, end = Math.min(a0, a1), inGap = smooth(-.06, .16, edge - s) * smooth(-.25, .25, end);
        // (a lip along its ends; along the ledge's edge none, nothing to throw a ball off it)
        h += .06 * Math.exp(-((end / .2) ** 2)) * (1 - inGap) * (s < edge ? 1 : 0) - f.depth * inGap;
        calm = Math.min(calm, 1 - inGap);
      } else if (f.kind === 'kicker') {
        const a = along(f.t, t);
        if (a < -f.len - .2 || a > f.fall + 4.3) continue;
        // (across: a share of the floor's width it covers, from one side; all of it by default)
        let cover = 1;
        if (f.across) { const lo = f.across[0] * hw, hi = f.across[1] * hw; cover = smooth(lo - .3, lo + .1, du) * (1 - smooth(hi - .1, hi + .3, du)); }
        let k;
        if (a <= 0) { const x = Math.max(0, (a + f.len) / f.len); k = f.h * x * x; }
        else if (a <= f.fall) k = f.h - (f.h + f.drop) * smooth(0, f.fall, a);
        // (and the basin it lands in, back up to the floor over 4 m)
        else k = -f.drop * (1 - smooth(f.fall, f.fall + 4, a));
        h += k * cover;
        calm = Math.min(calm, 1 - .7 * cover * (1 - smooth(-f.len, -f.len - .5, a)));
      } else if (f.kind === 'quick') {
        const a = along(f.t, t);
        if (Math.abs(a) > f.r + .5) continue;
        const r = Math.hypot(a, u - f.u);
        h -= .07 * (1 - smooth(f.r * .6, f.r, r));
        calm = Math.min(calm, smooth(f.r * .7, f.r + .2, r));
      } else if (f.kind === 'chute') {
        const a0 = along(f.t0, t), a1 = along(t, f.t1);
        if (a0 < -1 || a1 < -1) continue;
        const ends = smooth(-.8, .8, a0) * smooth(-.8, .8, a1), x = Math.min(1, Math.abs(du) / f.width);
        h -= f.deep * ends * (1 - x * x) * (1 - x * x);
        calm = Math.min(calm, 1 - ends * (1 - smooth(f.width, f.width + .4, Math.abs(du))));
      } else if (f.kind === 'bank') {
        const a0 = along(f.t0, t), a1 = along(t, f.t1);
        if (a0 < -2 || a1 < -2) continue;
        const ends = smooth(-2, 1.5, a0) * smooth(-2, 1.5, a1), s = (du * f.outer) / Math.max(.5, hw);
        h += f.h * ends * Math.pow(smooth(.05, 1.05, s), 1.4);
      }
    }
    out.calm = calm;
    return h;
  }
  const _o = {};
  // the floor's height over his sand at (t, u): the profile and the features, and his ripple (`ripple`) where the
  // ground is not calmed
  // whether a stone may lie at (t, u): not in a sinkhole, trench, quicksand or chute, nor on a kicker
  const bare = (t, u) => {
    for (const f of feats) {
      if ((f.kind === 'pit' || f.kind === 'quick') && Math.hypot(along(f.t, t), u - f.u) < f.r + .8) return false;
      if ((f.kind === 'trench' || f.kind === 'chute') && along(f.t0, t) > -1 && along(t, f.t1) > -1) return false;
      if (f.kind === 'kicker' && along(f.t, t) > -f.len - .3 && along(f.t, t) < f.fall + .5) return false;
    }
    return true;
  };
  const ground = (t, u, ripple = 0) => { const h = base(dOf(t)) + features(t, u, _o); return h + ripple * _o.calm; };
  // the floor's height along the middle (for the heights in the slot things are measured from)
  const lift = t => Math.max(0, base(dOf(t)));
  // how far (t, u) is from the nearer wall's foot: his, from the slot at his sand (`s`), where the floor is his; from the
  // slot at the floor's height where it is raised (the sand banked against the walls where they meet it)
  const toWall = (t, u, s) => {
    const his = Math.min(u - (s.centre - s.left), s.centre + s.right - u), w = smooth(0, .3, lift(t));
    if (w <= 0) return his;
    const i = room(t);
    return his + (Math.min(u - (mid[i] - half[i]), mid[i] + half[i] - u) - his) * w;
  };
  // the sand's span across at t: his (`from`, `to`), widened to the widest the slot is (as the floods wore it: `worn`)
  // from his sand up to past the floor (where the floor is raised the walls' feet are higher, and may stand farther out)
  const _w = {};
  const sandSpan = (t, from, to, worn = slot) => {
    const top = lift(t) + .6;
    for (let y = Math.min(.4, base(dOf(t)) - .2); y < top; y += .3) { worn(t, y, _w); from = Math.min(from, _w.centre - _w.left - .35); to = Math.max(to, _w.centre + _w.right + .35); }
    return [from, to];
  };
  // what the walk (and the bot, along its line) keeps away from: each sinkhole and quicksand, a trench's gap
  const avoid = feats.filter(f => f.kind === 'pit' || f.kind === 'quick').map(f => ({ t: f.t, u: f.u, clear: f.r + .8 }));
  const trenches = feats.filter(f => f.kind === 'trench');
  // a place across at t (the walk's line) pushed off what it keeps away from, kept between low and high: round a
  // sinkhole or quicksand to the side with room (the line's own side if both have), and on to a trench's ledge
  const keepOff = (t, u, low, high) => {
    for (const a of avoid) {
      const da = along(a.t, t);
      if (Math.abs(da) >= a.clear) continue;
      const du = u - a.u;
      if (Math.hypot(da, du) >= a.clear) continue;
      const reach = Math.sqrt(a.clear * a.clear - da * da), up = a.u + reach, down = a.u - reach, fitsUp = up <= high, fitsDown = down >= low;
      u = fitsUp && fitsDown ? (du >= 0 ? up : down) : fitsUp ? up : fitsDown ? down : high - a.u > a.u - low ? high : low;
    }
    for (const f of trenches) {
      if (along(f.t0, t) < -1.5 || along(t, f.t1) < -2.5) continue;
      const i = room(t), edge = mid[i] + f.side * (half[i] - f.ledge + .5);
      u = f.side > 0 ? Math.max(u, Math.min(edge, high)) : Math.min(u, Math.max(edge, low));
    }
    return u;
  };
  // the cart's table: kind, t, u, and the kind's own numbers
  const table = new Float32Array(feats.length * 8);
  feats.forEach((f, n) => {
    const row = {
      pit: [f.r, f.depth, 0, 0, 0],
      trench: [along(f.t0, f.t1), f.side, f.ledge, f.depth, f.half],
      kicker: [f.len, f.h, f.drop, f.fall, 0],
      quick: [f.r, 0, 0, 0, 0],
      chute: [along(f.t0, f.t1), f.width, f.deep, 0, 0],
      bank: [along(f.t0, f.t1), f.h, f.outer, 0, 0],
      rock: [f.r, f.every, 0, 0, 0],
    }[f.kind];
    const t = f.t0 !== undefined && f.kind !== 'bank' && f.kind !== 'chute' && f.kind !== 'trench' ? f.t : f.t0 ?? f.t;
    table.set([KIND[f.kind], t, f.u, ...row], n * 8);
  });
  return { ground, bare, lift, toWall, sandSpan, keepOff, base, origin, dOf, tOf, features: feats, avoid, table };
}
