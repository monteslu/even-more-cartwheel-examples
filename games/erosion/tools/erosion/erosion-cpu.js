// The floods of mrdoob's Erosion (Codevember 2026 / 19, MIT; vendor/LICENSE), erosion.js, on the CPU: the same
// model, constants and steps, its four compute kernels (measure, convey, turn, wear) written as loops over the
// same buffers in the same order, so the walls come out worn as his do. (His ran on the GPU at page load; here it
// runs once when the cart's canyon asset is built.)
import { FLOOD, LENGTH, curvature } from './vendor/canyon.js';
import { sampleField } from './vendor/canyon-geometry.js';

const SIM = {
  steps: 480, standing: 80, top: 3.5,
  speed: 2.5, fastest: 6,
  rate: 8e-4, power: 2.5,
  load: 2.5, wash: .15,
  bend: .6, radius: 3, lag: 2.5, span: 8,
  attack: 1.2,
  soft: .3,
  smooth: .05,
  narrow: 1.5, least: .08,
  rounding: 4, evening: 3,
  mixing: .5, floorEase: .3, surfaceEase: .25
};
const random = n => { const s = Math.sin(n * 127.1 + 311.7) * 43758.5453; return s - Math.floor(s); };
const smoothstep = (a, b, x) => { const t = Math.min(1, Math.max(0, (x - a) / (b - a))); return t * t * (3 - 2 * t); };

function floods(field, cutting, standing) {
  const { columns, rows, left, right, y } = field, list = [];
  let highest = 0;
  for (let ci = 0; ci < columns; ci++) highest = Math.max(highest, y[ci * rows + rows - 1]);
  const total = cutting + standing, areas = [];
  for (let step = 0; step < total; step++) {
    const floor = Math.max(0, (highest - SIM.top) * (1 - step / cutting)), depth = FLOOD.least + FLOOD.range * random(step) ** 2;
    areas.length = 0;
    for (let ci = 0; ci < columns; ci += 4) {
      let area = 0;
      for (let j = 1; j < rows - 1; j++) {
        const i = ci * rows + j, level = y[i];
        if (level < floor || level > floor + depth) continue;
        const gap = left[i] + right[i];
        if (gap > SIM.least) area += gap * (y[i + 1] - y[i - 1]) / 2;
      }
      areas.push(area);
    }
    areas.sort((a, b) => a - b);
    list.push({ floor, depth, discharge: SIM.speed * areas[areas.length >> 1] });
  }
  return list;
}

function alongColumns(values, columns, rows, passes) {
  let from = values, to = new Float32Array(values.length);
  for (let pass = 0; pass < passes; pass++) {
    for (let c = 0; c < columns; c++) {
      const a = ((c + columns - 2) % columns) * rows, b = ((c + columns - 1) % columns) * rows, m = c * rows, d = ((c + 1) % columns) * rows, e = ((c + 2) % columns) * rows;
      for (let r = 0; r < rows; r++) to[m + r] = (from[a + r] + from[e + r] + 4 * (from[b + r] + from[d + r]) + 6 * from[m + r]) / 16;
    }
    [from, to] = [to, from];
  }
  return from;
}

export function erodeCanyon({ length = 1, rate = 1, onProgress = null } = {}) {
  const field = sampleField(), { columns, rows } = field, N = columns * rows;
  const schedule = floods(field, Math.round(SIM.steps * length), Math.round(SIM.standing * length));
  const stands = [0, 1].map(side => {
    const out = new Float32Array(N);
    for (let i = 0; i < N; i++) out[i] = side ? field.flat[N + i] - field.centre[i] : field.centre[i] - field.flat[i];
    return alongColumns(out, columns, rows, SIM.rounding);
  });
  // base: per cell of both walls (left then right) x stands, y hardness, z height, w weight; place: centre, dy, bend
  const bx = new Float32Array(N * 2), by = new Float32Array(N * 2), bz = new Float32Array(N * 2), bw = new Float32Array(N * 2);
  const pc = new Float32Array(N), pdy = new Float32Array(N), pbend = new Float32Array(N);
  for (let ci = 0; ci < columns; ci++) {
    const bend = curvature(ci / columns * LENGTH);
    for (let j = 0; j < rows; j++) {
      const i = ci * rows + j, dy = (field.y[ci * rows + Math.min(rows - 1, j + 1)] - field.y[ci * rows + Math.max(0, j - 1)]) / 2;
      bx[i] = stands[0][i]; by[i] = field.hardness[i * 2]; bz[i] = field.y[i]; bw[i] = field.weight[i];
      bx[N + i] = stands[1][i]; by[N + i] = field.hardness[i * 2 + 1]; bz[N + i] = field.y[i]; bw[N + i] = field.weight[i];
      pc[i] = field.centre[i]; pdy[i] = dy; pbend[i] = bend;
    }
  }
  const worn = [new Float32Array(N * 2), new Float32Array(N * 2)];
  const midX = new Float32Array(N), midY = new Float32Array(N), conveyance = new Float32Array(columns), mixed = new Float32Array(N), bendBuf = new Float32Array(N);
  const keepMix = new Float32Array(N);
  for (let i = 0; i < N; i++) keepMix[i] = Math.exp(pdy[i] / -SIM.mixing);
  const COLUMN = LENGTH / columns, keepLag = Math.exp(-COLUMN / SIM.lag), across = (SIM.span * COLUMN) ** 2;
  const TWO3 = 2 / 3;
  let from = 0;
  for (let step = 0; step < schedule.length; step++) {
    const { floor, depth, discharge } = schedule[step], back = worn[from], after = worn[1 - from];
    // 1. measure
    for (let i = 0; i < N; i++) {
      const l = bx[i] + back[i], r = bx[N + i] + back[N + i];
      midX[i] = pc[i] + (r - l) * .5; midY[i] = l + r;
    }
    // 2. convey
    for (let column = 0; column < columns; column++) {
      let run = 0, sum = 0;
      const o = column * rows;
      for (let j = 0; j < rows; j++) {
        const i = o + j, gap = Math.max(midY[i], 0), keep = keepMix[i];
        run = j === 0 ? gap : run * keep + gap * (1 - keep);
        mixed[i] = run;
      }
      for (let j = rows - 1; j >= 0; j--) {
        const i = o + j, forward = mixed[i], keep = keepMix[i];
        run = j === rows - 1 ? forward : run * keep + forward * (1 - keep);
        mixed[i] = run;
        const gap = midY[i], y = bz[i];
        if (y >= floor && y <= floor + depth && gap > SIM.least) sum += gap * Math.pow(run * .5, TWO3) * pdy[i];
      }
      conveyance[column] = sum;
    }
    // 3. turn
    for (let row = 0; row < rows; row++) {
      let lagged = 0;
      for (let n = 0; n < columns * 2; n++) {
        const column = n % columns, i = column * rows + row;
        const a = ((column + SIM.span) % columns) * rows + row, b = ((column - SIM.span + columns) % columns) * rows + row;
        const curved = pbend[i] + (midX[a] + midX[b] - midX[i] * 2) / across;
        lagged = lagged * keepLag + curved * (1 - keepLag);
        if (n >= columns) bendBuf[i] = lagged;
      }
    }
    // 4. wear
    for (let i = 0; i < N * 2; i++) {
      const side = i >= N, cell = side ? i - N : i, column = (cell / rows) | 0, row = cell - column * rows;
      const y = bz[i], gap = midY[cell], was = back[i];
      let now = was;
      const wet = smoothstep(floor - SIM.floorEase, floor + .05, y) * (1 - smoothstep(floor + depth - SIM.surfaceEase, floor + depth + SIM.surfaceEase, y));
      if (wet > 0 && gap > SIM.least && row > 0 && row < rows - 1) {
        const speed = Math.min(discharge * Math.pow(mixed[cell] * .5, TWO3) / Math.max(conveyance[column], 1e-3), SIM.fastest);
        const offset = side ? N : 0, wrapped = c => ((c + columns) % columns) * rows + row + offset;
        const st = j => bx[j] + back[j];
        const here = st(i), upstream = st(wrapped(column - 1)), downstream = st(wrapped(column + 1)), above = st(i + 1), below = st(i - 1);
        const outer = Math.min(1, Math.max(-1, bendBuf[cell] * SIM.radius)) * (side ? 1 : -1) * SIM.bend + 1;
        const facing = Math.max(Math.min(1.5, Math.max(-.6, (upstream - downstream) / (2 * COLUMN))) * SIM.attack + 1, .2);
        const load = (Math.exp((y - floor) / -SIM.load) * (1 - SIM.wash) + SIM.wash) * Math.min(gap / SIM.narrow, 1);
        const soft = Math.exp((by[i] - .5) * (-2 * SIM.soft));
        const abrasion = Math.pow(speed, SIM.power) * (SIM.rate * rate) * outer * facing * load * soft;
        const proud = ((upstream + downstream + above + below) * .25 - here) * (SIM.smooth * rate) * Math.min(speed / SIM.speed, 1);
        now += Math.max(0, abrasion + proud) * bw[i] * wet;
      }
      after[i] = now;
    }
    from = 1 - from;
    if (onProgress && step % 40 === 39) onProgress((step + 1) / schedule.length);
  }
  const read = worn[from], recession = new Float32Array(N * 2);
  for (let side = 0; side < 2; side++) recession.set(alongColumns(read.slice(side * N, (side + 1) * N), columns, rows, SIM.evening), side * N);
  let sum = 0, most = 0;
  for (const value of recession) { sum += value; most = Math.max(most, value); }
  return { field, recession, steps: schedule.length, cells: N * 2, mean: sum / recession.length, most };
}
