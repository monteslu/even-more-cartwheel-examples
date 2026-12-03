import { MathUtils, Vector3 } from 'three';
import { BEAMS, LENGTH, apart, centre, depth, floorHeight, opening, slot, wrap } from './canyon.js';

// The steel ball (ball.js) rolls the canyon from the start, round its loop, at a
// walker's pace, the camera low behind it (walkView), until the visitor takes
// over and rolls it: W A S D or arrows push it the way they point as the camera
// looks, Shift harder; on a touch screen one finger rolls it on, turning by how
// far the finger has gone aside from where it came down. A mouse turns the view
// about it the way it moves, two fingers do (dragging it, as on a map) and pinch,
// and the wheel brings it nearer or farther: during the walk, without stopping
// it. The camera follows behind it, as far back as the walls let it, and comes
// round after it as it rolls on. With the ball hidden, the same keys walk the
// camera instead, Q / E to sink and rise up the slot. R returns to the walk,
// from where the ball is, the ball rolling back to its line (or, on the walk,
// the camera back behind it).
//
// The walk is laid out once, as a track: a line through the slot and a pace
// along it, each smoothed so that nothing about the camera changes suddenly;
// the ball rolls along the line at the pace. The line is the middle of the slot at eye height,
// stepping round where the beams land, then eased through the bends as a
// walker would (smoothed, and kept 45 cm from the walls, a few times over)
// and measured by its own length, so that the pace is the walker's and
// not the canyon's (along the centreline, the outside of a bend went by
// at twice the speed of the inside). The pace slows as a beam comes into
// view and where the crack opens overhead, and picks up between. (The camera
// had a gaze of its own once, worked out along the walk: turning to each beam
// and up at the glowing walls and the sky. Behind the ball, it turned off it.)
const EYE = 1.6, SPEED = 1.36;
// The walk starts with the ball 8.75 m past where the third beam lands.
const START = wrap(BEAMS[Math.min(2, BEAMS.length - 1)].floorT + 8.75);
const { clamp, smoothstep } = MathUtils;

// Where a point is along the canyon: its t, starting the search from a guess.
// (`out` to fill, in what goes round every frame.)
export function locate(point, guess = 0, out = {}) {
  const c = out.c ??= {};
  let t = guess;
  for (let i = 0; i < 6; i++) { centre(t, c); t += (point.x - c.x) * c.tx + (point.z - c.z) * c.tz; }
  centre(t, c);
  out.t = wrap(t); out.u = (point.x - c.x) * c.nx + (point.z - c.z) * c.nz;
  return out;
}
// Which way a view looks, from its turn (yaw: 0 looks along +z, more to the
// right) and its tilt (pitch: up), into `out`; and back.
export const facing = (yaw, pitch, out) => out.set(-Math.sin(yaw) * Math.cos(pitch), Math.sin(pitch), Math.cos(yaw) * Math.cos(pitch));
const anglesOf = (x, y, z) => ({ yaw: Math.atan2(-x, z), pitch: Math.atan2(y, Math.hypot(x, z)) });
const angle = a => Math.atan2(Math.sin(a), Math.cos(a));

const _s = {};

// Gaussian smoothing of a closed loop of samples, `sigma` samples wide.
function smoothLoop(values, sigma) {
  const n = values.length, reach = Math.ceil(sigma * 3), out = new Float64Array(n), padded = new Float64Array(n + 2 * reach);
  const weights = Array.from({ length: 2 * reach + 1 }, (_, k) => Math.exp(-.5 * ((k - reach) / sigma) ** 2));
  const total = weights.reduce((a, b) => a + b, 0);
  for (let i = 0; i < padded.length; i++) padded[i] = values[((i - reach) % n + n) % n];
  for (let i = 0; i < n; i++) {
    let sum = 0;
    for (let k = 0; k <= 2 * reach; k++) sum += padded[i + k] * weights[k];
    out[i] = sum / total;
  }
  return out;
}
// Catmull-Rom between samples b and c of four (a curve through them all).
const cubic = (a, b, c, d, f) => .5 * (2 * b + (c - a) * f + (2 * a - 5 * b + 4 * c - d) * f * f + (3 * b - a - 3 * c + d) * f * f * f);

// The line: every 10 cm along the canyon, the middle of the slot at eye
// height; near where each line of light lands (the main beam's and the
// smaller ones' beside it) it steps aside, so the walk goes round the
// beams rather than through them. Then eased
// through the bends, and resampled every 10 cm of its own length.
const STEP = .1;
// Where each line of light lands (the main beam and the smaller ones beside
// it), and how far to keep from it.
const LANDINGS = BEAMS.flatMap(beam => {
  const c = centre(beam.floorT, {});
  return beam.lines.map(({ dt, size }) => ({ x: beam.x + c.tx * dt, z: beam.z + c.tz * dt, clear: 1.1 + .8 * size }));
});
// Between which places across the canyon there is room to walk at t: for a
// body, from the waist up to over the head, CLEARANCE from either wall.
const CLEARANCE = .62, rooms = new Float64Array(Math.round(LENGTH / STEP) * 2);
for (let i = 0; i < rooms.length / 2; i++) {
  let low = -Infinity, high = Infinity;
  for (const y of [1.1, EYE, 2]) { slot(i * STEP, y, _s); low = Math.max(low, _s.centre - _s.left + CLEARANCE); high = Math.min(high, _s.centre + _s.right - CLEARANCE); }
  rooms[i * 2] = low; rooms[i * 2 + 1] = high;
}
const room = t => { const i = Math.round(wrap(t) / STEP) % (rooms.length / 2); return [rooms[i * 2], rooms[i * 2 + 1]]; };
// The middle of the slot at 1.4 m, smoothed along the canyon over a couple of
// metres either way (canyon.js's walkingCentre, from a table of the slot every
// STEP, 2 m past either end, as all it asks for lies on that grid).
const PAD = 20, middles = Float64Array.from({ length: Math.round(LENGTH / STEP) + 2 * PAD }, (_, k) => { slot((k - PAD) * STEP, 1.4, _s); return _s.centre + (_s.right - _s.left) / 2; });
const WALKING = Array.from({ length: 9 }, (_, m) => Math.exp(-.5 * ((m - 4) * .5 / 1.1) ** 2)), WALKING_SUM = WALKING.reduce((a, b) => a + b, 0);
const walkingCentre = i => WALKING.reduce((sum, w, m) => sum + middles[i + PAD + (m - 4) * 5] * w, 0) / WALKING_SUM;
const line = (() => {
  const count = Math.round(LENGTH / STEP), xs = new Float64Array(count), zs = new Float64Array(count), c = {};
  for (let i = 0; i < count; i++) {
    const t = i * STEP;
    let u = walkingCentre(i);
    centre(t, c);
    for (const landing of LANDINGS) {
      const du = (c.x + c.nx * u - landing.x) * c.nx + (c.z + c.nz * u - landing.z) * c.nz;
      const dt = (c.x - landing.x) * c.tx + (c.z - landing.z) * c.tz, d = Math.hypot(du, dt);
      if (d < landing.clear) u += Math.sign(du || 1) * (landing.clear - d) * Math.exp(-((dt / 1.5) ** 2));
    }
    const [low, high] = room(t);
    u = low < high ? clamp(u, low, high) : (low + high) / 2;
    xs[i] = c.x + c.nx * u; zs[i] = c.z + c.nz * u;
  }
  // Eased through the bends, then back between the walls where that cut a
  // corner, over and over, less of each each time: what is left is a line
  // drawn taut round the fins, CLEARANCE from them.
  let x = xs, z = zs;
  for (let pass = 0; pass < 16; pass++) {
    const sigma = 14 - 9 * pass / 15;
    x = smoothLoop(x, sigma); z = smoothLoop(z, sigma);
    for (let i = 0; i < count; i++) {
      const at = locate({ x: x[i], z: z[i] }, i * STEP), [low, high] = room(at.t);
      const u = low < high ? clamp(at.u, low, high) : (low + high) / 2;
      x[i] = at.c.x + at.c.nx * u; z[i] = at.c.z + at.c.nz * u;
    }
  }
  // And once more, lightly, for the corners the last pass's walls left.
  x = smoothLoop(x, 4); z = smoothLoop(z, 4);
  // By its own length.
  const along = new Float64Array(count + 1);
  for (let i = 0; i < count; i++) along[i + 1] = along[i] + Math.hypot(x[(i + 1) % count] - x[i], z[(i + 1) % count] - z[i]);
  const total = along[count], n = Math.round(total / STEP), ds = total / n;
  const px = new Float64Array(n), pz = new Float64Array(n), pt = new Float64Array(n), ground = new Float64Array(n);
  for (let j = 0, i = 0; j < n; j++) {
    const s = j * ds;
    while (along[i + 1] < s) i++;
    const f = (s - along[i]) / (along[i + 1] - along[i]), k = (i + 1) % count;
    px[j] = x[i] + (x[k] - x[i]) * f; pz[j] = z[i] + (z[k] - z[i]) * f;
    const at = locate({ x: px[j], z: pz[j] }, i * STEP);
    pt[j] = at.t; ground[j] = floorHeight(at.t, at.u) + EYE;
  }
  // Heights smoothed over a few metres, so the walk does not bob over the sand;
  // and which way it runs at each sample.
  const tx = new Float64Array(n), tz = new Float64Array(n);
  for (let j = 0; j < n; j++) {
    const a = (j + 1) % n, b = (j + n - 1) % n, x = px[a] - px[b], z = pz[a] - pz[b], l = Math.hypot(x, z) || 1;
    tx[j] = x / l; tz[j] = z / l;
  }
  return { px, py: smoothLoop(ground, 15), pz, pt, tx, tz, n, ds, total };
})();
const wrapS = s => s - Math.floor(s / line.total) * line.total;
// Ahead of s along the line, the shorter way round (negative: behind).
const aheadOf = (from, to) => wrapS(to - from + line.total / 2) - line.total / 2;
function linePoint(s, target) {
  const f = wrapS(s) / line.ds, i = Math.floor(f) % line.n, a = f - Math.floor(f), n = line.n;
  const i0 = (i - 1 + n) % n, i2 = (i + 1) % n, i3 = (i + 2) % n;
  return target.set(cubic(line.px[i0], line.px[i], line.px[i2], line.px[i3], a), cubic(line.py[i0], line.py[i], line.py[i2], line.py[i3], a), cubic(line.pz[i0], line.pz[i], line.pz[i2], line.pz[i3], a));
}
function lineT(s) {
  const f = wrapS(s) / line.ds, i = Math.floor(f) % line.n, j = (i + 1) % line.n;
  return wrap(line.pt[i] + (wrap(line.pt[j] - line.pt[i] + LENGTH / 2) - LENGTH / 2) * (f - Math.floor(f)));
}
// The line's sample nearest (x, z): of every `stride`th, or of those within 4 m
// of the sample `hint`.
function nearest(x, z, hint = -1, stride = 1) {
  const n = line.n, from = hint < 0 ? 0 : hint - 40, to = hint < 0 ? n : hint + 41;
  let best = 0, distance = Infinity;
  for (let k = from; k < to; k += stride) { const j = (k + n) % n, d = (line.px[j] - x) ** 2 + (line.pz[j] - z) ** 2; if (d < distance) { distance = d; best = j; } }
  return best;
}
// Where (x, z) is by the line: how far along it (s, m, not wrapped) and off it
// (off, m, to its right), from its nearest sample (i), into `out`.
function project(x, z, out = {}, hint = -1) {
  const i = nearest(x, z, hint), dx = x - line.px[i], dz = z - line.pz[i], tx = line.tx[i], tz = line.tz[i];
  out.i = i; out.s = i * line.ds + dx * tx + dz * tz; out.off = dx * tz - dz * tx;
  return out;
}
// Where along the line each beam is passed closest.
const passing = BEAMS.map(beam => nearest(beam.x, beam.z) * line.ds);

// The pace: slower from 18 m before a beam until just past it, and under
// the open crack; faster between. Smoothed over metres, scaled to SPEED on
// average, and summed into the time at every sample.
const timing = (() => {
  const pace = new Float64Array(line.n);
  for (let j = 0; j < line.n; j++) {
    const s = j * line.ds;
    let slow = 0;
    for (const at of passing) { const d = aheadOf(s, at); slow = Math.max(slow, smoothstep(d, -4, 1) * (1 - smoothstep(d, 10, 18))); }
    pace[j] = 1 - .45 * slow - .2 * opening(line.pt[j]);
  }
  const smooth = smoothLoop(pace, 40), time = new Float64Array(line.n + 1);
  for (let j = 0; j < line.n; j++) time[j + 1] = time[j] + line.ds / ((smooth[j] + smooth[(j + 1) % line.n]) / 2);
  const scale = line.total / SPEED / time[line.n];
  for (let j = 0; j <= line.n; j++) time[j] *= scale;
  return time;
})();
export const TOUR_PERIOD = timing[line.n];
// Where along the line the walk is at a time on its own clock (from the
// line's first sample).
function lineAt(clock) {
  const c = clock - Math.floor(clock / TOUR_PERIOD) * TOUR_PERIOD;
  let lo = 0, hi = line.n;
  while (hi - lo > 1) { const mid = (lo + hi) >> 1; if (timing[mid] <= c) lo = mid; else hi = mid; }
  return (lo + (c - timing[lo]) / (timing[lo + 1] - timing[lo])) * line.ds;
}
// The walk's clock at its start.
const ORIGIN = (() => {
  let best = 0, distance = Infinity;
  for (let j = 0; j < line.n; j++) { const d = apart(line.pt[j], START); if (d < distance) { distance = d; best = j; } }
  return timing[best];
})();

// The walk's camera at `time`: WALK.behind metres back from where the ball rolls,
// looking past it; as high over the sand as the visitor's camera looks past the
// ball (its middle and FOLLOW.lift), and a little up (FOLLOW.pitch), as theirs does
// at first. Back along the line as it runs from WALK.chord metres back, so that it
// turns through the bends as they come, not as the line under it does, where that
// keeps WALK.clear of the walls; nearer the line where it does not, eased in and
// out over metres. (Back along the line itself, it looked into the outer wall of
// every bend.)
const WALK = { behind: 4, chord: 6, height: .9, clear: .45 };
// Following the ball, when the visitor has it: how far behind it the camera keeps
// (m), nearest and farthest; how high over its middle it looks (m); how far it
// keeps from the walls (m); and how far up past it it looks at first.
const FOLLOW = { distance: 4, near: 1.5, far: 9, lift: .5, clear: .3, pitch: .16 };
const _ball = new Vector3(), _back = new Vector3(), _on = new Vector3();
// The ball's place at s and the camera's on the chord and on the line, raised.
function behind(s, ball, chord, on) {
  linePoint(s, ball); linePoint(s - WALK.chord, _back); linePoint(s - WALK.behind, on);
  const x = ball.x - _back.x, z = ball.z - _back.z, f = WALK.behind / Math.hypot(x, z);
  chord.set(ball.x - x * f, ball.y + (_back.y - ball.y) * f, ball.z - z * f);
  ball.y += WALK.height - EYE; chord.y += WALK.height - EYE; on.y += WALK.height - EYE;
}
const chordWay = (() => {
  const raw = new Float64Array(line.n), ball = new Vector3(), chord = new Vector3(), q = new Vector3(), gap = {}, at = {};
  for (let j = 0; j < line.n; j++) {
    behind(j * line.ds, ball, chord, _on);
    let w = 10;
    for (; w > 0; w--) {
      q.lerpVectors(_on, chord, w / 10);
      locate(q, lineT(j * line.ds - WALK.behind), at);
      slot(at.t, q.y, gap);
      if (at.u > gap.centre - gap.left + WALK.clear && at.u < gap.centre + gap.right - WALK.clear) break;
    }
    raw[j] = w / 10;
  }
  const reach = Math.round(1.5 / line.ds), least = new Float64Array(line.n);
  for (let j = 0; j < line.n; j++) { let m = 1; for (let k = -reach; k <= reach; k++) m = Math.min(m, raw[(j + k + line.n) % line.n]); least[j] = m; }
  return smoothLoop(least, .6 / line.ds);
})();
const _chord = new Vector3();
export function walkView(time, target = { position: new Vector3(), yaw: 0, pitch: 0, s: 0, t: 0 }) {
  const s = lineAt(ORIGIN + time), p = target.position, f = wrapS(s) / line.ds, i = Math.floor(f) % line.n;
  behind(s, _ball, _chord, _on);
  p.lerpVectors(_on, _chord, MathUtils.lerp(chordWay[i], chordWay[(i + 1) % line.n], f - Math.floor(f)));
  const { yaw, pitch } = anglesOf(_ball.x - p.x, _ball.y - p.y, _ball.z - p.z);
  target.yaw = yaw; target.pitch = pitch + FOLLOW.pitch;
  target.s = s; target.t = locate(p, lineT(s - WALK.behind)).t;
  return target;
}

// The walk's line, for what else goes along it (ball.js): its length, its
// samples' spacing, places and ways, the point and the place along the canyon so
// many metres on, distances along it wrapped and ahead the shorter way round,
// and where a point is by it.
export const PATH = { total: line.total, step: line.ds, n: line.n, x: line.px, z: line.pz, tx: line.tx, tz: line.tz, point: linePoint, t: lineT, wrap: wrapS, ahead: aheadOf, project };

const nearestTourTime = point => timing[nearest(point.x, point.z, -1, 2)] - ORIGIN;
// The walk's time where it is s metres along its line.
const tourTimeAt = s => { const f = wrapS(s) / line.ds, j = Math.floor(f) % line.n; return MathUtils.lerp(timing[j], timing[j + 1], f - Math.floor(f)) - ORIGIN; };

// `ball`: what the walk rolls and the visitor takes over (ball.js). `room`: the
// slot the visitor goes about in, as canyon.js's slot() (the worn one).
export function createViewer(camera, canvas, { ball, reducedMotion = false, start = 0, room = slot } = {}) {
  const view = walkView(start), position = view.position.clone(), aim = new Vector3(), focus = new Vector3();
  const tourFov = camera.fov, keys = new Set(), pointers = new Map();
  let yaw = view.yaw, pitch = view.pitch, fov = camera.fov, mode = 'tour', blend = 1, tourTime = start, where = view.t;
  let distance = FOLLOW.distance, arm = FOLLOW.distance, raised = 0, clock = 0, turned = -Infinity, steering = null, orbited = false, walkYaw = view.yaw, walkPitch = view.pitch;
  facing(yaw, pitch, aim).add(position);
  // Onto the camera behind the ball (follow), from where it is, no farther back
  // than `far`; and off it, the view as it was.
  const toRig = (far = Infinity) => { focus.copy(ball.position).y += FOLLOW.lift; arm = Math.min(position.distanceTo(focus), far); blend = 0; };
  const offRig = () => { ({ yaw, pitch } = anglesOf(aim.x - position.x, aim.y - position.y, aim.z - position.z)); blend = 0; };
  // Taking over from the walk: the ball, the view as the walk had it (or, with no
  // ball, the walker, from there).
  const takeOver = () => {
    if (mode !== 'tour') return;
    orbited = false;
    if (ball.enabled) { mode = 'ball'; toRig(FOLLOW.far); } else { mode = 'free'; blend = 0; }
  };
  // Turned about the ball, or brought nearer or farther, during the walk: the walk
  // goes on, the ball rolling along it, and the camera is the visitor's (follow),
  // turned with the walk and as much more as they turn it, until R.
  const walking = () => mode === 'tour' && ball.enabled;
  const orbit = () => { if (!orbited) { orbited = true; toRig(); } };
  // Nearer and farther: the camera behind the ball, or the lens.
  const zoom = f => {
    if (walking()) orbit(); else takeOver();
    if (mode === 'ball' || orbited) distance = clamp(distance * f, FOLLOW.near, FOLLOW.far); else fov = clamp(fov * f, 20, 90);
  };
  const look = (dx, dy, scale) => {
    if (walking()) orbit(); else takeOver();
    yaw += dx * scale; pitch = mode === 'free' ? clamp(pitch - dy * scale, -1.45, 1.5) : clamp(pitch - dy * scale, -1.2, 1.1);
    turned = clock;
  };
  // A mouse turns the view the way it moves. One finger rolls the ball on (or
  // walks), turning by how far it has gone aside from where it came down; two turn
  // the view about it (as on a map) and pinch.
  canvas.addEventListener('pointerdown', e => {
    canvas.setPointerCapture(e.pointerId);
    const touch = e.pointerType !== 'mouse';
    pointers.set(e.pointerId, { x: e.clientX, y: e.clientY, x0: e.clientX, touch });
    canvas.focus({ preventScroll: true });
    if (touch) { steering = pointers.size === 1 ? e.pointerId : null; if (steering !== null) takeOver(); }
  });
  canvas.addEventListener('pointermove', e => {
    const last = pointers.get(e.pointerId);
    if (!last) return;
    const touches = [...pointers.values()].filter(p => p.touch), apart = () => Math.hypot(touches[0].x - touches[1].x, touches[0].y - touches[1].y);
    const before = last.touch && touches.length === 2 ? apart() : 0;
    const dx = e.clientX - last.x, dy = e.clientY - last.y;
    last.x = e.clientX; last.y = e.clientY;
    if (e.pointerId === steering || Math.abs(dx) + Math.abs(dy) === 0) return;
    if (before) zoom(before / Math.max(1, apart()));
    // (Each of two fingers moves the view by half its way: by the way between them.)
    look(dx, dy, (last.touch ? -1 / Math.max(1, touches.length) : 1) * fov / 60 * .0042);
  });
  const release = e => { pointers.delete(e.pointerId); if (e.pointerId === steering) steering = null; };
  canvas.addEventListener('pointerup', release); canvas.addEventListener('pointercancel', release);
  canvas.addEventListener('wheel', e => { e.preventDefault(); zoom(Math.exp(clamp(e.deltaY, -200, 200) * .0012)); }, { passive: false });
  window.addEventListener('keydown', e => {
    if (/INPUT|SELECT|TEXTAREA/.test(e.target.tagName) || e.metaKey || e.ctrlKey) return;
    if (/^(KeyW|KeyA|KeyS|KeyD|KeyQ|KeyE|Arrow\w+)$/.test(e.code)) { keys.add(e.code); takeOver(); if (e.code.startsWith('Arrow')) e.preventDefault(); }
    if (e.code === 'ShiftLeft' || e.code === 'ShiftRight') keys.add('Shift');
  });
  window.addEventListener('keyup', e => { keys.delete(e.code); if (e.code.startsWith('Shift')) keys.delete('Shift'); });
  window.addEventListener('blur', () => { keys.clear(); pointers.clear(); steering = null; });

  const forward = new Vector3(), right = new Vector3(), velocity = new Vector3(), wish = new Vector3(), back = new Vector3(), reach = new Vector3(), want = new Vector3(), gap = {}, at = {};
  // Keep the walker inside the slot, 30 cm from either wall at its height,
  // above the sand and below the rim.
  function collide(p) {
    locate(p, where, at);
    where = at.t;
    p.y = clamp(p.y, floorHeight(at.t, at.u) + .5, depth(at.t) - 1.5);
    room(at.t, p.y, gap);
    const low = gap.centre - gap.left + .3, high = gap.centre + gap.right - .3, u = low < high ? clamp(at.u, low, high) : (low + high) / 2;
    p.x += at.c.nx * (u - at.u); p.z += at.c.nz * (u - at.u);
  }
  // How far from `from` along `direction` the camera can go, up to `length`,
  // before it comes within FOLLOW.clear of a wall or the rim (from where it is
  // first clear of them: the ball may lie closer to a wall than that).
  function clear(from, direction, length) {
    let guess = ball.t, inside = false;
    for (let d = .15; d < length; d += .15) {
      reach.copy(from).addScaledVector(direction, d);
      guess = locate(reach, guess, at).t;
      room(at.t, reach.y, gap);
      if (at.u > gap.centre - gap.left + FOLLOW.clear && at.u < gap.centre + gap.right - FOLLOW.clear && reach.y < depth(at.t) - 1.5) inside = true;
      else if (inside) return d - .15;
    }
    return inside ? length : Math.min(length, 1.5);
  }
  // The camera behind the ball, as far back along the view as the walls let it
  // (raised over it where they come in too close); level with what it looks at,
  // when looking up. Once it has come round, it is put on the line through what
  // it looks at, every frame, as the view is turned: only how far back it is and
  // how much it is raised ease. (Eased towards its place as well, as at first, it
  // lagged the view as it was turned, and the ball swam about the picture, the
  // more as it was turned faster, and jumped where a wall drew it in.)
  const armTo = (p, out) => facing(yaw, p, out).negate();
  function follow(dt) {
    const k = 1 - Math.exp(-dt * 4);
    focus.x = ball.position.x; focus.z = ball.position.z; focus.y += (ball.position.y + FOLLOW.lift - focus.y) * k;
    const level = Math.min(pitch, 0);
    let best = 0, need = 0;
    for (const raise of [0, .35, .7, 1]) {
      const r = clear(focus, armTo(Math.max(level - raise, -1.3), back), distance);
      if (r > best + .2 || raise === 0) { best = r; need = raise; }
      // (No higher than straight down, more or less: the rest look the same way.)
      if (best >= Math.min(distance, 1.6) || level - raise <= -1.3) break;
    }
    raised = Math.abs(need - raised) < 1e-3 ? need : raised + (need - raised) * k;
    armTo(Math.max(level - raised, -1.3), back);
    // (Drawn in at once, and let out slowly; never into the ball.)
    const free = Math.max(raised === need ? best : clear(focus, back, distance), .9);
    arm = free < arm ? free : arm + (free - arm) * (1 - Math.exp(-dt * 1.5));
    want.copy(back).multiplyScalar(arm).add(focus);
    if (blend < 1) position.lerp(want, 1 - Math.exp(-dt * (3 + 9 * blend))); else position.copy(want);
    collide(position);
    facing(yaw, pitch, reach).multiplyScalar(12).add(focus);
    aim.lerp(reach, blend < 1 ? 1 - Math.exp(-dt * (3 + 12 * blend)) : 1);
  }

  return {
    get mode() { return mode; },
    get tourTime() { return MathUtils.euclideanModulo(tourTime, TOUR_PERIOD); },
    set tourTime(value) { tourTime = value; },
    get where() { return where; },
    // Back to the walk: from where the ball is, or where it passes nearest (or, on
    // it, back to its view).
    reset() {
      distance = FOLLOW.distance;
      if (mode === 'tour') { if (orbited) { orbited = false; offRig(); } return; }
      tourTime = mode === 'ball' ? tourTimeAt(ball.s) : nearestTourTime(position);
      if (mode === 'ball') offRig(); else blend = 0;
      mode = 'tour';
    },
    update(dt, advance = true) {
      clock += dt;
      // The ball hidden, the walker walks (or the walk no longer turns about it);
      // shown again, it is put down ahead.
      if (!ball.enabled && (mode === 'ball' || orbited)) { if (mode === 'ball') mode = 'free'; orbited = false; offRig(); }
      else if (ball.enabled && mode === 'free') { facing(yaw, 0, reach); ball.drop(position.x + reach.x * 3, position.z + reach.z * 3, where); mode = 'ball'; toRig(); }
      if (mode === 'tour') {
        if (advance && !reducedMotion) tourTime += dt;
        walkView(tourTime, view);
        ball.follow(view.s, dt);
        fov += (tourFov - fov) * (1 - Math.exp(-dt));
        if (orbited) {
          blend = Math.min(1, blend + dt / 1.2);
          yaw += angle(view.yaw - walkYaw); pitch = clamp(pitch + view.pitch - walkPitch, -1.2, 1.1);
          follow(dt);
        } else {
          blend = Math.min(1, blend + dt / 3);
          const k = blend < 1 ? 1 - Math.exp(-dt * 2.5) : 1;
          position.lerp(view.position, k);
          yaw += angle(view.yaw - yaw) * k; pitch += (view.pitch - pitch) * k;
          where = view.t;
          facing(yaw, pitch, aim).add(position);
        }
        walkYaw = view.yaw; walkPitch = view.pitch;
      } else {
        // A finger's way aside from where it came down turns the way on, the
        // farther the faster.
        const finger = pointers.get(steering), aside = finger ? finger.x - finger.x0 : 0;
        yaw += Math.sign(aside) * clamp((Math.abs(aside) - 10) / (Math.min(innerWidth, innerHeight) * .35), 0, 1) * 1.8 * dt;
        facing(yaw, 0, forward); right.set(-forward.z, 0, forward.x);
        const on = (keys.has('KeyW') || keys.has('ArrowUp') || finger ? 1 : 0) - (keys.has('KeyS') || keys.has('ArrowDown') ? 1 : 0);
        const side = (keys.has('KeyD') || keys.has('ArrowRight') ? 1 : 0) - (keys.has('KeyA') || keys.has('ArrowLeft') ? 1 : 0);
        wish.copy(forward).multiplyScalar(on).addScaledVector(right, side);
        if (mode === 'ball') {
          blend = Math.min(1, blend + dt / 1.2);
          if (wish.lengthSq() > 0) wish.normalize();
          ball.roll(wish, dt, keys.has('Shift'));
          // Rolled on, the view comes round after it (unless it was turned a
          // moment ago), as far as it goes the way the view looks.
          const v = ball.velocity, speed = Math.hypot(v.x, v.z);
          if (on > 0 && speed > .3 && clock - turned > 1) {
            const d = angle(anglesOf(v.x, 0, v.z).yaw - yaw);
            yaw += d * (1 - Math.exp(-dt * 1.6 * Math.min(1, speed / 2) * smoothstep(Math.cos(d), .1, .6)));
          }
          fov += (tourFov - fov) * (1 - Math.exp(-dt * 2));
          follow(dt);
        } else {
          const speed = keys.has('Shift') ? 4 : 1.3;
          if (keys.has('KeyE')) wish.y += 1;
          if (keys.has('KeyQ')) wish.y -= 1;
          if (wish.lengthSq() > 0) wish.normalize().multiplyScalar(speed);
          velocity.lerp(wish, 1 - Math.exp(-dt * 6));
          position.addScaledVector(velocity, dt);
          collide(position);
          facing(yaw, pitch, aim).add(position);
        }
      }
      camera.position.copy(position);
      camera.lookAt(aim);
      if (Math.abs(camera.fov - fov) > 1e-4) { camera.fov = fov; camera.updateProjectionMatrix(); }
      // (Its matrices now, for what goes by them before the frame is drawn: the
      // ball's reflection is drawn only while the ball is in the picture.)
      camera.updateMatrixWorld();
    }
  };
}
