import { BufferGeometry, Float32BufferAttribute, IcosahedronGeometry, Uint32BufferAttribute } from 'three';
import { toCreasedNormals } from 'three/examples/jsm/utils/BufferGeometryUtils.js';
import { createNoise, mix, randomSeed } from './noise.js';
import { GRID, LENGTH, bowlAt, centre, chipped, depth, floorHeight, hardness, hooked, lipRadius, bowlWeight, seam, slot, wrap, SEAM } from './canyon.js';
import { BREAK, setBack, setNumber, stackPlace } from './breaks.js';

// The canyon as meshes: each wall one grid round the whole loop, columns
// along the canyon and rows up the wall, over the lip and out across the
// plateau; the sand one grid between them. Two resolutions of the same
// grids: the view's, cut into chunks along the canyon for culling, and a
// coarse one every few rows and columns (BAKE), its ridges rounder, whose
// vertices the light bake (bake.js) traces from.
// Every vertex of either knows its place among the coarse one's, in the
// attribute `bake`: the index of the coarse vertex below and behind it, and
// how far it is from there to the next column and the next row, so it can
// read the light there between the four round it.
//
// Rows are dense where people look closely (4.5 cm at the foot of the
// walls) and coarser overhead (14 cm above 20 m), as canyon.js's GRID, whose
// shapes are no sharper than that; the beds' ribs and laminae are the
// material's.
const Y0 = -1.5, { fine: FINE, coarse: COARSE, fineTop: FINE_TOP, coarseFrom: COARSE_FROM } = GRID;
export const ROWS = { wall: 0, lip: 10, plateau: 9, floor: 24 };
const PLATEAU = 14;
// Row coordinate of height y: ∫ dy / spacing(y).
const slope = (COARSE - FINE) / (COARSE_FROM - FINE_TOP);
function rowCoordinate(y) {
  if (y <= FINE_TOP) return (y - Y0) / FINE;
  const below = (FINE_TOP - Y0) / FINE;
  if (y <= COARSE_FROM) return below + Math.log((FINE + slope * (y - FINE_TOP)) / FINE) / slope;
  return below + Math.log(COARSE / FINE) / slope + (y - COARSE_FROM) / COARSE;
}
function rowHeight(r) {
  const below = (FINE_TOP - Y0) / FINE, middle = Math.log(COARSE / FINE) / slope;
  if (r <= below) return Y0 + r * FINE;
  if (r <= below + middle) return FINE_TOP + (FINE * Math.exp((r - below) * slope) - FINE) / slope;
  return COARSE_FROM + (r - below - middle) * COARSE;
}
// A fixed number of wall rows, enough for the deepest stretch; each column
// spreads them from Y0 to its own lip.
ROWS.wall = Math.ceil(rowCoordinate(36)) + 1;
// The bake's grid: every second column (28 cm) and every third row up the
// walls (20 to 60 cm), every second over the lip, all of the plateau's and
// the sand's.
export const BAKE = { colStep: 2, wallRowStep: 3, lipRowStep: 2 };

// The columns and rows of a grid every so many of the full one's. A row's
// key is its place in the full column of rows: wall, lip, then plateau.
function gridLines(columns, { colStep = 1, wallRowStep = 1, lipRowStep = 1 } = {}) {
  const cols = [];
  for (let i = 0; i < columns; i += colStep) cols.push(i);
  if (cols[cols.length - 1] !== columns) cols.push(columns);
  const wallRows = [];
  for (let j = 0; j < ROWS.wall; j += wallRowStep) wallRows.push(j);
  if (wallRows[wallRows.length - 1] !== ROWS.wall - 1) wallRows.push(ROWS.wall - 1);
  const lipRows = [];
  for (let k = 1; k <= ROWS.lip; k += lipRowStep) lipRows.push(k);
  if (lipRows[lipRows.length - 1] !== ROWS.lip) lipRows.push(ROWS.lip);
  const plateauRows = Array.from({ length: ROWS.plateau }, (_, k) => k + 1);
  const keys = [...wallRows, ...lipRows.map(k => ROWS.wall - 1 + k), ...plateauRows.map(k => ROWS.wall + ROWS.lip - 1 + k)];
  return { cols, wallRows, lipRows, plateauRows, keys };
}
// Where `value` falls in an ascending list: the entry at or below it (never
// the last) and the fraction of the way on to the next.
function cellOf(list, value) {
  let i = 0;
  while (i < list.length - 2 && list[i + 1] <= value) i++;
  return [i, (value - list[i]) / (list[i + 1] - list[i])];
}

// The walls as the erosion (erosion.js) starts from them and as the meshes
// then read them back, on a grid of every `colStep`th column and `rowStep`th
// wall row: each wall's place along the canyon and up it (`t`, `height`), how
// far it stands from the slot's centre (`left`, `right`) and
// its rock's hardness.
//
// The grid follows the arêtes. Where one of its edges crosses from a bowl to
// the next (canyon.js, bowlAt()), the nearer of its ends is moved along it on
// to the arête, so that every edge of the rock runs along the mesh's own:
// sharp, and one line from any side. (On a plain grid, the rows and columns
// each caught an arête in their own place, and it showed as a saw; rounded
// over enough of them not to, the canyon was hung with cloth.) `snapped`
// marks the vertices on an arête; `bowl` is the bowl each vertex lay in before
// (and `flute`, the flute), `flat` how far across the canyon its wall was.
const _slid = [0, 0];
export function sampleField({ spacing = GRID.column, colStep = 1, rowStep = 1, flutes = true, rounding = 1 } = {}) {
  const around = Math.round(LENGTH / spacing), { cols, wallRows } = gridLines(around, { colStep, wallRowStep: rowStep });
  const columns = cols.length - 1, rows = wallRows.length, n = columns * rows;
  const field = {
    columns, rows, centre: new Float32Array(n), y: new Float32Array(n), left: new Float32Array(n), right: new Float32Array(n), weight: new Float32Array(n),
    t: new Float32Array(n * 2), height: new Float32Array(n * 2), flat: new Float32Array(n * 2), along: new Float32Array(n * 2), up: new Float32Array(n * 2), bowl: new Uint16Array(n * 2), flute: new Uint16Array(n * 2), snapped: new Uint8Array(n * 2), hardness: new Float32Array(n * 2)
  };
  const c = {}, s = {}, b = {}, u = new Float32Array(n * 2);
  const put = (i, side, t, y) => {
    const k = i + side * n, across = s.centre + (side ? s.right : -s.left);
    field.t[k] = t; field.height[k] = y; u[k] = across;
    const slid = hooked(t, y, side, _slid, s);
    field.along[k] = slid[0]; field.up[k] = slid[1];
    field.hardness[i * 2 + side] = hardness(c.x + c.nx * across + c.tx * slid[0], y + slid[1], c.z + c.nz * across + c.tz * slid[0]);
  };
  for (let ci = 0; ci < columns; ci++) {
    const t = cols[ci] / around * LENGTH, scale = rowCoordinate(depth(t) - lipRadius(t)) / (ROWS.wall - 1);
    centre(t, c);
    for (let j = 0; j < rows; j++) {
      const i = ci * rows + j, y = rowHeight(wallRows[j] * scale);
      slot(t, y, s, 1, rounding);
      field.centre[i] = s.centre; field.y[i] = y; field.weight[i] = bowlWeight(t, y, s);
      for (let side = 0; side < 2; side++) { const k = i + side * n; put(i, side, t, y); field.flat[k] = u[k]; field.bowl[k] = s.bowl[side]; field.flute[k] = flutes ? s.flute[side] : 0; }
    }
  }
  // The arêtes: along each edge of the grid whose ends lie in different
  // bowls, where the first one's gives out (by halving); the nearer end goes
  // there, unless another edge's crossing is nearer still. Then the flutes',
  // with the vertices the bowls have left (a vertex that went to a flute's
  // would leave a notch in the fin beside it).
  for (let side = 0; side < 2; side++) {
    const nearest = new Float32Array(n).fill(1), toT = new Float32Array(n), toY = new Float32Array(n), o = side * n;
    const search = (labels, key, free) => {
      const cross = (i, k, wrapped) => {
        const a = labels[i + o], z = labels[k + o];
        if (a === z || (key === 'flute' && (!a || !z || field.bowl[i + o] !== field.bowl[k + o]))) return;
        const t0 = cols[Math.floor(i / rows)] / around * LENGTH, t1 = cols[Math.floor(k / rows)] / around * LENGTH + wrapped, y0 = field.y[i], y1 = field.y[k];
        let lo = 0, hi = 1;
        for (let step = 0; step < 8; step++) { const mid = (lo + hi) / 2; if (bowlAt(mix(t0, t1, mid), mix(y0, y1, mid), side, b)[key] === a) lo = mid; else hi = mid; }
        const at = (lo + hi) / 2, end = at < .5 ? i : k, far = at < .5 ? at : 1 - at;
        if (far < nearest[end] && (!free || free(end))) { nearest[end] = far; toT[end] = mix(t0, t1, at) - (end === k ? wrapped : 0); toY[end] = mix(y0, y1, at); }
      };
      for (let ci = 0; ci < columns; ci++) for (let j = 1; j < rows - 1; j++) {
        const i = ci * rows + j;
        if (field.weight[i] < .02) continue;
        cross(i, ci === columns - 1 ? j : i + rows, ci === columns - 1 ? LENGTH : 0);
        if (j < rows - 2) cross(i, i + 1, 0);
      }
    };
    search(field.bowl, 'bowl');
    if (flutes) { const taken = nearest.map(v => v < 1 ? 1 : 0); search(field.flute, 'flute', end => !taken[end]); }
    for (let i = 0; i < n; i++) if (nearest[i] < 1) {
      centre(toT[i], c); slot(toT[i], toY[i], s, 1, rounding);
      field.snapped[i + o] = 1;
      put(i, side, toT[i], toY[i]);
      if (flutes) { const b2 = bowlAt(toT[i], toY[i], side, b); if (b2.v - b2.next < .05) u[i + o] += (side ? 1 : -1) * chipped(toT[i], toY[i], side, b2.meet) * field.weight[i]; }
    }
    // (The seams give out towards the arêtes, where the water runs fastest and
    // rounds the rock: notched there too, the fins' edges wriggled.)
    const calm = fromEdges(field, side);
    for (let i = 0; i < n; i++) if (calm[i] < 1) { centre(field.t[i + o], c); field.hardness[i * 2 + side] += SEAM.weak * (1 - calm[i]) * seam(c.x + c.nx * u[i + o] + c.tx * field.along[i + o], field.height[i + o] + field.up[i + o], c.z + c.nz * u[i + o] + c.tz * field.along[i + o]); }
    const wall = side ? field.right : field.left;
    for (let i = 0; i < n; i++) wall[i] = side ? u[i + n] - field.centre[i] : field.centre[i] - u[i];
  }
  return field;
}

// How far the slot reaches along each of the given directions, from the sand
// to the rim, with `margin` metres of rock round it: what the sun's shadow
// map has to cover.
export function extent(axes, margin) {
  const bounds = axes.map(() => [Infinity, -Infinity]), c = {}, s = {};
  for (let t = 0; t < LENGTH; t += .5) for (let y = -1, top = depth(t) + 1; ; y = Math.min(top, y + 2)) {
    slot(t, y, s); centre(t, c);
    for (const u of [s.centre - s.left, s.centre + s.right]) axes.forEach((axis, k) => {
      const v = (c.x + c.nx * u) * axis.x + y * axis.y + (c.z + c.nz * u) * axis.z;
      bounds[k][0] = Math.min(bounds[k][0], v - margin); bounds[k][1] = Math.max(bounds[k][1], v + margin);
    });
    if (y === top) break;
  }
  return bounds;
}

// The slot as worn: slot() with each wall moved back by the floods' wear
// at (t, y), between the field's columns and rows. (For what stands in the
// slot, such as the sand streams; the walk needs only slot(), as the floods
// only take rock away.)
export function wornSlot(eroded) {
  if (!eroded) return slot;
  const { field: { columns, rows }, recession } = eroded, cells = columns * rows;
  return (t, y, out = {}, ...rest) => {
    slot(t, y, out, ...rest);
    const f = ((t / LENGTH * columns) % columns + columns) % columns, c0 = Math.floor(f), fc = f - c0, c1 = (c0 + 1) % columns;
    const r = Math.min(rows - 1.001, Math.max(0, rowCoordinate(y) / (rowCoordinate(depth(t) - lipRadius(t)) / (rows - 1)))), j = Math.floor(r), fr = r - j;
    const at = (side, ci) => { const i = side * cells + ci * rows + j; return recession[i] + (recession[i + 1] - recession[i]) * fr; };
    out.left += at(0, c0) + (at(0, c1) - at(0, c0)) * fc;
    out.right += at(1, c0) + (at(1, c1) - at(1, c0)) * fc;
    return out;
  };
}
// The canyon on a grid: `field`, the walls on it (sampleField()), moved back
// by what the floods wore from them (`eroded`: the fine field's recession, at
// the same columns and rows); then the lip and the plateau over each wall, and
// the sand between. Returns the positions and the bake places of each. A bake
// place is the index of the coarse vertex below and behind, sixteen times
// over, plus which of the four round it lie in the vertex's own bowl (a bit
// for each: the light does not cross an arête); and how far it is from there
// to the next column and the next row.
function evaluate({ columns, field, eroded = null, coarse, steps = {} }) {
  const worn = eroded?.recession, whole = eroded?.field, cells = field.columns * field.rows, wornCells = whole ? whole.columns * whole.rows : 0;
  const { cols, wallRows, lipRows, plateauRows } = gridLines(columns, steps), lines = gridLines(columns, BAKE);
  const bakeCols = lines.cols.length, bakeRows = lines.keys.length, bakeFloor = ROWS.floor + 1, bakeWall = lines.wallRows.length;
  const nRows = wallRows.length + lipRows.length + plateauRows.length, nCols = cols.length;
  const sides = [0, 1].map(() => ({ position: new Float32Array(nCols * nRows * 3), bake: new Float32Array(nCols * nRows * 3) }));
  const floor = { position: new Float32Array(nCols * (ROWS.floor + 1) * 3), bake: new Float32Array(nCols * (ROWS.floor + 1) * 3) };
  const rowPlaces = new Map();
  const c = {}, s = {}, top = [0, 0];
  // The bowl of a vertex of the coarse grid (rows over the walls' have none).
  const bowlOf = (side, col, row) => row < bakeWall && row >= 0 ? coarse.bowl[side * coarse.columns * coarse.rows + (col % coarse.columns) * coarse.rows + row] : -1;
  for (let ci = 0; ci < nCols; ci++) {
    const column = cols[ci], fraction = column / columns, t = fraction * LENGTH;
    const [bc, fc] = cellOf(lines.cols, column);
    centre(t, c);
    const H = depth(t), lip = lipRadius(t), y1 = H - lip, scale = rowCoordinate(y1) / (ROWS.wall - 1);
    const put = (side, row, u, y, key, bowl = -1) => {
      const i = ci * nRows + row, out = sides[side];
      out.position[i * 3] = c.x + c.nx * u; out.position[i * 3 + 1] = y; out.position[i * 3 + 2] = c.z + c.nz * u;
      if (!rowPlaces.has(key)) rowPlaces.set(key, cellOf(lines.keys, key));
      const [br, fr] = rowPlaces.get(key);
      out.bake.set(bakePlace(side, bc, br, fc, fr, bowl), i * 3);
    };
    let row = 0;
    const y0 = r => rowHeight(r * scale);
    const at = (ci % field.columns) * field.rows, wornAt = whole ? (column % whole.columns) * whole.rows : 0;
    for (let j = 0; j < wallRows.length; j++) {
      for (let side = 0; side < 2; side++) {
        const k = side * cells + at + j, snapped = field.snapped[k], r = wallRows[j];
        const back = worn ? wornBack(side, column, r, snapped ? (field.t[k] - t) / LENGTH * columns : 0, snapped ? (field.height[k] - y0(r)) / (y0(r + 1) - y0(r)) : 0) : 0;
        const u = field.centre[at + j] + (side ? field.right[at + j] + back : -field.left[at + j] - back);
        if (j === wallRows.length - 1) top[side] = u;
        centre(field.t[k] + field.along[k], c);
        put(side, row, u, field.height[k] + field.up[k], wallRows[j], field.bowl[k]);
        centre(t, c);
      }
      row++;
    }
    // The lip: a quarter circle turning over into the plateau.
    for (const k of lipRows) {
      const phi = k / ROWS.lip * Math.PI / 2;
      for (let side = 0; side < 2; side++) put(side, row, top[side] + (side ? 1 : -1) * lip * (1 - Math.cos(phi)), y1 + lip * Math.sin(phi), ROWS.wall - 1 + k);
      row++;
    }
    // The plateau, out to PLATEAU m, and its last row a skirt dropped to
    // below the sand: the rock is only its surfaces, and the skirt closes
    // the hollow behind each wall (with the bake's black floor), so that no
    // light leaks in there to bleed out at the foot of the walls.
    for (const k of plateauRows) {
      const skirt = k === ROWS.plateau, d = PLATEAU * (Math.min(k, ROWS.plateau - 1) / (ROWS.plateau - 1)) ** 2;
      for (let side = 0; side < 2; side++) put(side, row, top[side] + (side ? 1 : -1) * (lip + d), skirt ? Y0 - .1 : H - .03 * d, ROWS.wall + ROWS.lip - 1 + k);
      row++;
    }
    // The sand, from 25 cm inside one wall to 25 cm inside the other at its foot.
    slot(t, 0, s);
    if (worn) {
      // (The walls' feet, worn back: the row at the sand.)
      const j = Math.min(ROWS.wall - 1, Math.ceil(rowCoordinate(0) / scale));
      s.left += worn[wornAt + j]; s.right += worn[wornCells + wornAt + j];
    }
    const from = s.centre - s.left - .25, to = s.centre + s.right + .25;
    for (let k = 0; k <= ROWS.floor; k++) {
      const u = from + (to - from) * k / ROWS.floor, i = ci * (ROWS.floor + 1) + k, below = Math.min(k, ROWS.floor - 1);
      floor.position[i * 3] = c.x + c.nx * u; floor.position[i * 3 + 1] = floorHeight(t, u, s); floor.position[i * 3 + 2] = c.z + c.nz * u;
      floor.bake[i * 3] = (2 * bakeCols * bakeRows + bc * bakeFloor + below) * 16 + 15; floor.bake[i * 3 + 1] = fc; floor.bake[i * 3 + 2] = k - below;
    }
  }
  // The floods' wear at a column and a row, and so far off them (a vertex on
  // an arête reads it where it is, not where it was: read there, the wear
  // stepped from one to the next, and the arête was beaded).
  function wornBack(side, column, row, dc, dr) {
    const { columns: around, rows } = whole, o = side * wornCells, wrapped = c => ((c % around) + around) % around;
    const c0 = column + Math.floor(dc), fc = dc - Math.floor(dc), r = Math.min(rows - 1, Math.max(0, row + dr)), r0 = Math.min(rows - 2, Math.floor(r)), fr = r - r0;
    const along = c => { const i = o + wrapped(c) * rows + r0; return worn[i] + (worn[i + 1] - worn[i]) * fr; };
    return dc || dr ? along(c0) + (along(c0 + 1) - along(c0)) * fc : worn[o + wrapped(column) * rows + row];
  }
  // Where a vertex in a bowl reads the bake: between those of the four coarse
  // vertices round it that lie in the bowl too; where none does (the bowl only
  // pokes into their cell), at the nearest one that does, a cell or two off.
  // (All four, as at first, lit tabs of one face with the other's light.)
  function bakePlace(side, bc, br, fc, fr, bowl) {
    const cell = (c, r, mask, x, y) => [((side * bakeCols + c) * bakeRows + r) * 16 + mask, x, y];
    if (bowl < 0) return cell(bc, br, 15, fc, fr);
    let mask = 0;
    for (let k = 0; k < 4; k++) { const other = bowlOf(side, bc + (k & 1), br + (k >> 1)); if (other === bowl || other < 0) mask |= 1 << k; }
    if (mask) return cell(bc, br, mask, fc, fr);
    let best = Infinity, at = null;
    for (let dc = -2; dc <= 3; dc++) for (let dr = -2; dr <= 3; dr++) {
      const c = (bc + dc + bakeCols - 1) % (bakeCols - 1), r = br + dr;
      if (bowlOf(side, c, r) !== bowl) continue;
      const d = (dc - fc) ** 2 + (dr - fr) ** 2;
      if (d < best) { best = d; at = [c, r]; }
    }
    return at ? cell(at[0], at[1], 1, 0, 0) : cell(bc, br, 15, fc, fr);
  }
  return { sides, floor, nCols, nRows, bakePlace };
}

// Normals of a grid from its neighbours (one-sided at the edges), turned
// towards the slot. The loop closes: the first and last columns coincide,
// so each looks past the other.
function gridNormals(position, nCols, nRows, flip, bowl = null) {
  const normal = new Float32Array(position.length);
  const p = (ci, r, axis) => position[(ci * nRows + r) * 3 + axis];
  for (let ci = 0; ci < nCols; ci++) {
    const before = ci === 0 ? nCols - 2 : ci - 1, after = ci === nCols - 1 ? 1 : ci + 1;
    for (let r = 0; r < nRows; r++) {
      let a = before, b = after, r0 = Math.max(0, r - 1), r1 = Math.min(nRows - 1, r + 1);
      if (bowl) {
        // (Towards a neighbour over an arête, only as far as here.)
        const own = bowl[ci * nRows + r], same = (c, row) => bowl[c * nRows + row] === own;
        const left = same(a, r), right = same(b, r), below = same(ci, r0), above = same(ci, r1);
        if (left !== right) { if (left) b = ci; else a = ci; }
        if (below !== above) { if (below) r1 = r; else r0 = r; }
      }
      const tx = p(b, r, 0) - p(a, r, 0), ty = p(b, r, 1) - p(a, r, 1), tz = p(b, r, 2) - p(a, r, 2);
      const ux = p(ci, r1, 0) - p(ci, r0, 0), uy = p(ci, r1, 1) - p(ci, r0, 1), uz = p(ci, r1, 2) - p(ci, r0, 2);
      let nx = ty * uz - tz * uy, ny = tz * ux - tx * uz, nz = tx * uy - ty * ux;
      const l = Math.hypot(nx, ny, nz) * (flip ? -1 : 1) || 1;
      const i = (ci * nRows + r) * 3;
      normal[i] = nx / l; normal[i + 1] = ny / l; normal[i + 2] = nz / l;
    }
  }
  return normal;
}

// Two triangles per cell, wound to face the slot.
function gridIndex(nCols, nRows, flip) {
  const index = new Uint32Array((nCols - 1) * (nRows - 1) * 6);
  let k = 0;
  for (let ci = 0; ci < nCols - 1; ci++) for (let r = 0; r < nRows - 1; r++) {
    const a = ci * nRows + r, b = a + nRows, c = a + 1, d = b + 1;
    if (flip) index.set([a, c, b, b, c, d], k); else index.set([a, b, c, b, d, c], k);
    k += 6;
  }
  return index;
}

function geometryFrom(position, normal, bake, index, name) {
  const geometry = new BufferGeometry();
  geometry.setAttribute('position', new Float32BufferAttribute(position, 3));
  geometry.setAttribute('normal', new Float32BufferAttribute(normal, 3));
  geometry.setAttribute('bake', new Float32BufferAttribute(bake, 3));
  geometry.setIndex(index instanceof Uint32BufferAttribute ? index : new Uint32BufferAttribute(index, 1));
  geometry.computeBoundingBox(); geometry.computeBoundingSphere();
  geometry.name = name;
  return geometry;
}

// The broken edges of a wall (breaks.js), and the mesh brought to them: as for
// the arêtes, wherever an edge of the grid crosses from a piece of the rock to
// one set back by more than STEP_LEAST more or less, the nearer of its ends
// that lies on no arête is moved along it to where the two part (its position,
// its normal and its place on the wall, `t` and `height`, with it; the rock's
// surface is as it was). Returns the piece each vertex of the grid lies in (0:
// not set back), the vertices moved, and which way each is set back: as the
// wall faces, smoothed over half a metre or so, so that a fin is set back
// straight.
const STEP_LEAST = .012;
// How much of its set-back each vertex of a wall takes: none on an arête, all
// of it from CALM m off. (The water runs fastest round the fins' edges and
// rounds what breaks there; and across an edge the mesh has no vertices to
// spare for a shelf's: it came out in pits and slivers.)
const CALM = [.08, .5];
// (Once for each field: the floods read it, and the mesh again.)
function fromEdges(field, side) { return (field.calm ??= [])[side] ??= calmFrom(field, side); }
function calmFrom({ columns, rows, y, bowl }, side) {
  const n = columns * rows, o = side * n, far = new Float32Array(n).fill(CALM[1]);
  for (let ci = 0; ci < columns; ci++) for (let j = 0; j < rows - 1; j++) {
    const i = ci * rows + j, k = ((ci + 1) % columns) * rows + j;
    if (bowl[o + i] !== bowl[o + k]) far[i] = far[k] = 0;
    if (bowl[o + i] !== bowl[o + i + 1]) far[i] = far[i + 1] = 0;
  }
  // (There and back, twice along for the loop's sake.)
  const step = GRID.column, reach = (i, k, d) => { if (far[k] + d < far[i]) far[i] = far[k] + d; };
  for (let pass = 0; pass < 2; pass++) {
    for (let c = 0; c < columns * 2; c++) { const a = (c % columns) * rows, b = ((c + columns - 1) % columns) * rows; for (let j = 0; j < rows; j++) { reach(a + j, b + j, step); if (j) reach(a + j, a + j - 1, y[a + j] - y[a + j - 1]); } }
    for (let c = columns * 2 - 1; c >= 0; c--) { const a = (c % columns) * rows, b = ((c + 1) % columns) * rows; for (let j = rows - 1; j >= 0; j--) { reach(a + j, b + j, step); if (j < rows - 1) reach(a + j, a + j + 1, y[a + j + 1] - y[a + j]); } }
  }
  return far.map(d => { const f = Math.min(1, Math.max(0, (d - CALM[0]) / (CALM[1] - CALM[0]))); return f * f * (3 - 2 * f); });
}
function breakWall(field, side, position, normal, nCols, nRows) {
  const { columns, rows } = field, n = columns * rows, o = side * n, top = 16.5;
  const t = field.t.slice(o, o + n), height = field.height.slice(o, o + n), at = new Float64Array(n), level = new Float64Array(n), calm = fromEdges(field, side), piece = new Int32Array(n), p = new Float32Array(n * 3), facing = new Float32Array(n * 3);
  for (let ci = 0; ci < columns; ci++) for (let j = 0; j < rows; j++) {
    const i = ci * rows + j, v = (ci * nRows + j) * 3;
    for (let axis = 0; axis < 3; axis++) { p[i * 3 + axis] = position[v + axis]; facing[i * 3 + axis] = normal[v + axis]; }
    at[i] = t[i] + field.along[o + i];
  }
  const backOf = (id, s, level, calm) => id ? setBack(side, id, s, level) * calm : 0;
  const setAt = (s, level, y, calm) => { if (y < .1 || y > top || calm === 0) return 0; const id = setNumber(level); return setBack(side, id, s, level) * calm > BREAK.least ? id : 0; };
  for (let ci = 0; ci < columns; ci++) for (let j = 1; j < rows - 1; j++) {
    const i = ci * rows + j, y = p[i * 3 + 1];
    if (field.weight[i] < .02 || y > top) continue;
    level[i] = stackPlace(p[i * 3], y, p[i * 3 + 2]);
    piece[i] = setAt(at[i], level[i], y, calm[i]);
  }
  const nearest = new Float32Array(n).fill(1), to = new Map();
  const cross = (i, k, wrapped) => {
    if (piece[i] === piece[k]) return;
    const a = piece[i], s0 = at[i], s1 = at[k] + wrapped, l0 = level[i], l1 = level[k], y0 = p[i * 3 + 1], y1 = p[k * 3 + 1], c0 = calm[i], c1 = calm[k];
    // (Nowhere near enough of a step.)
    if (Math.abs(backOf(a, (s0 + s1) / 2, (l0 + l1) / 2, (c0 + c1) / 2) - backOf(piece[k], (s0 + s1) / 2, (l0 + l1) / 2, (c0 + c1) / 2)) < STEP_LEAST * .7) return;
    let lo = 0, hi = 1;
    for (let step = 0; step < 7; step++) { const m = (lo + hi) / 2; if (setAt(mix(s0, s1, m), mix(l0, l1, m), mix(y0, y1, m), mix(c0, c1, m)) === a) lo = m; else hi = m; }
    const f = (lo + hi) / 2, s = mix(s0, s1, f), l = mix(l0, l1, f), free = v => !field.snapped[o + v];
    if (Math.abs(backOf(a, s, l, mix(c0, c1, f)) - backOf(setAt(mix(s0, s1, hi), mix(l0, l1, hi), mix(y0, y1, hi), mix(c0, c1, hi)), s, l, mix(c0, c1, f))) < STEP_LEAST) return;
    let end = f < .5 ? i : k;
    if (!free(end)) { end = end === i ? k : i; if (!free(end)) return; }
    const far = end === i ? f : 1 - f;
    if (far > .8 || far >= nearest[end]) return;
    nearest[end] = far; to.set(end, [end === i ? k : i, far, end === i ? wrapped : -wrapped]);
  };
  for (let ci = 0; ci < columns; ci++) for (let j = 1; j < rows - 2; j++) {
    const i = ci * rows + j;
    cross(i, ci === columns - 1 ? j : i + rows, ci === columns - 1 ? LENGTH : 0);
    cross(i, i + 1, 0);
  }
  // Which way it is set back.
  const ways = facing.slice(), spare = new Float32Array(n * 3), R = rows * 3;
  for (let pass = 0; pass < 3; pass++) {
    for (let ci = 0; ci < columns; ci++) {
      const a = ((ci + columns - 1) % columns) * R, b = ((ci + 1) % columns) * R, m = ci * R;
      for (let k = 0; k < R; k++) spare[m + k] = (ways[a + k] + 2 * ways[m + k] + ways[b + k]) / 4;
    }
    // (Seven rows' mean, as a running sum.)
    for (let ci = 0; ci < columns; ci++) for (let axis = 0; axis < 3; axis++) {
      const m = ci * R + axis;
      let sum = 4 * spare[m] + spare[m + 3] + spare[m + 6] + spare[m + 9];
      for (let j = 0; j < rows; j++) { ways[m + j * 3] = sum / 7; sum += spare[m + Math.min(rows - 1, j + 4) * 3] - spare[m + Math.max(0, j - 3) * 3]; }
    }
  }
  const p0 = p.slice(), n0 = facing.slice(), w0 = ways.slice(), t0 = t.slice(), h0 = height.slice(), at0 = at.slice(), level0 = level.slice(), calm0 = calm.slice();
  for (const [i, [k, f, wrapped]] of to) {
    for (let axis = 0; axis < 3; axis++) { const I = i * 3 + axis, K = k * 3 + axis; p[I] = mix(p0[I], p0[K], f); facing[I] = mix(n0[I], n0[K], f); ways[I] = mix(w0[I], w0[K], f); }
    t[i] = mix(t0[i], t0[k] + wrapped, f); height[i] = mix(h0[i], h0[k], f); at[i] = mix(at0[i], at0[k] + wrapped, f); level[i] = mix(level0[i], level0[k], f); calm[i] = mix(calm0[i], calm0[k], f);
  }
  for (const list of [facing, ways]) for (let i = 0; i < n * 3; i += 3) { const x = list[i], y = list[i + 1], z = list[i + 2], l = Math.sqrt(x * x + y * y + z * z) || 1; list[i] = x / l; list[i + 1] = y / l; list[i + 2] = z / l; }
  const pieces = new Int32Array(nCols * nRows), moved = new Uint8Array(nCols * nRows);
  for (let ci = 0; ci < nCols; ci++) for (let j = 0; j < rows; j++) {
    const i = (ci % columns) * rows + j, v = ci * nRows + j;
    for (let axis = 0; axis < 3; axis++) { position[v * 3 + axis] = p[i * 3 + axis]; normal[v * 3 + axis] = facing[i * 3 + axis]; }
    pieces[v] = piece[i]; moved[v] = to.has(i) ? 1 : 0;
  }
  // Where a vertex of the grid stands as part of a piece.
  const stands = (vertex, id) => {
    const x = position[vertex * 3], y = position[vertex * 3 + 1], z = position[vertex * 3 + 2];
    if (!id) return [x, y, z];
    const i = (Math.floor(vertex / nRows) % columns) * rows + vertex % nRows, back = setBack(side, id, at[i], level[i]) * calm[i];
    return [x - ways[i * 3] * back, y - ways[i * 3 + 1] * back, z - ways[i * 3 + 2] * back];
  };
  return { pieces, moved, t, height, at, level, calm, setAt, stands };
}

// How sharp the arêtes are, on the walls as worn: by the angle between the faces
// that meet at each vertex on one, from 0 (the rock only bends there, and is lit
// as one face) to 1 (its faces are lit each on their own; ANGLES, radians). `crisp`: at the vertices on an arête, a bowl's or a flute's.
// `sharp`: of the bowls' arêtes alone, at the vertices within a few cells of one
// as at the nearest; farther, 1. (Where two bowls meet at a shallow angle the
// rock is rounded over, flattened and worn: lit apart all the same, as at first,
// there were edges of light drawn across smooth walls.)
const ANGLES = { crisp: [.3, .7], sharp: [.2, .45] }, edgesMeasured = new WeakMap();
function measureEdges(field, recession = null) {
  if (edgesMeasured.has(field)) return edgesMeasured.get(field);
  const { columns, rows } = field, n = columns * rows, c = {}, crisp = new Float32Array(n * 2).fill(1), sharp = new Float32Array(n * 2).fill(1);
  for (let side = 0; side < 2; side++) {
    const o = side * n, p = new Float32Array(n * 3), angle = new Float32Array(n), known = new Uint8Array(n);
    for (let i = 0; i < n; i++) {
      const u = field.centre[i] + (side ? field.right[i] + (recession?.[o + i] ?? 0) : -field.left[i] - (recession?.[o + i] ?? 0));
      centre(field.t[o + i] + field.along[o + i], c);
      p[i * 3] = c.x + c.nx * u; p[i * 3 + 1] = field.height[o + i] + field.up[o + i]; p[i * 3 + 2] = c.z + c.nz * u;
    }
    // The faces round each: the triangles of its four cells, by the bowl and
    // flute of their corners that lie on no arête.
    const face = new Map(), facet = i => field.bowl[o + i] * 4096 + field.flute[o + i];
    for (let i = 0; i < n; i++) {
      const j = i % rows;
      if (!field.snapped[o + i] || j === 0 || j === rows - 1) continue;
      const ci = (i - j) / rows, a = ((ci + columns - 1) % columns) * rows, b = ((ci + 1) % columns) * rows, m = ci * rows;
      const ring = [b + j, b + j + 1, m + j + 1, a + j + 1, a + j, a + j - 1, m + j - 1, b + j - 1];
      face.clear();
      for (let k = 0; k < 8; k++) {
        const v = ring[k], w = ring[(k + 1) % 8], on = !field.snapped[o + v] ? v : !field.snapped[o + w] ? w : -1;
        if (on < 0) continue;
        const label = facet(on), x1 = p[v * 3] - p[i * 3], y1 = p[v * 3 + 1] - p[i * 3 + 1], z1 = p[v * 3 + 2] - p[i * 3 + 2], x2 = p[w * 3] - p[i * 3], y2 = p[w * 3 + 1] - p[i * 3 + 1], z2 = p[w * 3 + 2] - p[i * 3 + 2];
        if (!face.has(label)) face.set(label, [0, 0, 0]);
        const sum = face.get(label);
        sum[0] += y1 * z2 - z1 * y2; sum[1] += z1 * x2 - x1 * z2; sum[2] += x1 * y2 - y1 * x2;
      }
      let widest = -1, bowls = false;
      const list = [...face];
      for (let x = 0; x < list.length; x++) for (let y = x + 1; y < list.length; y++) {
        const [f, A] = list[x], [g, B] = list[y], l = Math.hypot(...A) * Math.hypot(...B);
        if (l < 1e-12) continue;
        const turn = Math.acos(Math.max(-1, Math.min(1, (A[0] * B[0] + A[1] * B[1] + A[2] * B[2]) / l)));
        if (turn > widest) { widest = turn; bowls = Math.floor(f / 4096) !== Math.floor(g / 4096); }
      }
      if (widest >= 0) { angle[i] = widest; known[i] = bowls ? 2 : 1; }
    }
    // (Evened out along each arête.)
    const step = (i, k) => { const j = i % rows + [0, 1, 1, 1, 0, -1, -1, -1][k], c = ((i - i % rows) / rows + [1, 1, 0, -1, -1, -1, 0, 1][k] + columns) % columns; return j < 0 || j >= rows ? -1 : c * rows + j; };
    for (let pass = 0; pass < 3; pass++) {
      const from = angle.slice();
      for (let i = 0; i < n; i++) if (known[i]) { let sum = from[i] * 2, total = 2; for (let k = 0; k < 8; k++) { const v = step(i, k); if (v >= 0 && known[v] === known[i]) { sum += from[v]; total++; } } angle[i] = sum / total; }
    }
    const value = (i, [least, most]) => { const f = Math.min(1, Math.max(0, (angle[i] - least) / (most - least))); return f * f * (3 - 2 * f); };
    for (let i = 0; i < n; i++) if (known[i]) crisp[o + i] = value(i, ANGLES.crisp);
    // (For the light, the sharpest of an arête's vertices within half a metre or
    // so: one soft one among them let the light of the one face on to the other
    // in a tab.)
    for (let pass = 0; pass < 5; pass++) {
      const from = angle.slice();
      for (let i = 0; i < n; i++) if (known[i] === 2) for (let k = 0; k < 8; k++) { const v = step(i, k); if (v >= 0 && known[v] === 2 && from[v] > angle[i]) angle[i] = from[v]; }
    }
    let reached = [];
    const taken = new Uint8Array(n);
    for (let i = 0; i < n; i++) if (known[i] === 2) { sharp[o + i] = value(i, ANGLES.sharp); taken[i] = 1; reached.push(i); }
    for (let ring = 0; ring < 6; ring++) {
      const next = new Map();
      for (const i of reached) for (let k = 0; k < 8; k++) { const v = step(i, k); if (v >= 0 && !taken[v]) next.set(v, Math.max(next.get(v) ?? 0, sharp[o + i])); }
      for (const [v, most] of next) { sharp[o + v] = most; taken[v] = 1; }
      reached = [...next.keys()];
    }
    const from = new Float32Array(n);
    for (let pass = 0; pass < 4; pass++) {
      from.set(sharp.subarray(o, o + n));
      for (let i = 0; i < n; i++) if (taken[i]) { let sum = from[i], total = 1; for (let k = 0; k < 8; k++) { const v = step(i, k); if (v >= 0 && taken[v]) { sum += from[v]; total++; } } sharp[o + i] = sum / total; }
    }
  }
  const found = { crisp, sharp };
  edgesMeasured.set(field, found);
  return found;
}

// The triangles of a wall's cells as the arêtes and the broken edges run
// through them, and its snapped vertices once for each bowl and piece that meet
// there, with that one's own normal (and, where the piece is set back, its own
// place), so that the faces either side of an edge are each lit as they lie. A
// cell's diagonal is turned to join two opposite snapped corners (the edge
// crosses it); each of its triangles lies in the bowl and the piece at its
// middle. And where a piece stands back from the next one, the broken side of
// the rock between them (`risers`).
const PIECE = 2 ** 22;
const bowlIn = label => Math.floor((label % PIECE) / 4096);
function followEdges(field, side, position, normal, nCols, nRows, split = true, broken = null, crisp = null) {
  const { columns, rows } = field, n = columns * rows, index = new Uint32Array((nCols - 1) * (nRows - 1) * 6), b = {};
  const copies = new Map(), extra = [], grid = nCols * nRows;
  const at = (ci, j) => side * n + (ci % columns) * rows + j, flip = side === 1;
  const t = broken?.t ?? field.t.subarray(side * n, (side + 1) * n), height = broken?.height ?? field.height.subarray(side * n, (side + 1) * n);
  const stands = broken?.stands ?? (vertex => [position[vertex * 3], position[vertex * 3 + 1], position[vertex * 3 + 2]]);
  // The copy of a snapped vertex for a bowl and piece, made as it is asked for.
  const copy = (vertex, label) => {
    let list = copies.get(vertex);
    if (!list) copies.set(vertex, list = []);
    let found = list.find(entry => entry.label === label);
    if (!found) {
      const piece = Math.floor(label / PIECE);
      found = { label, vertex, piece, id: list.length === 0 ? vertex : grid + extra.length, n: [0, 0, 0], p: stands(vertex, piece) };
      if (list.length) extra.push(found);
      list.push(found);
    }
    return found;
  };
  const add = (a, b, c) => {
    const p = (v, k) => position[v * 3 + k];
    const x1 = p(b, 0) - p(a, 0), y1 = p(b, 1) - p(a, 1), z1 = p(b, 2) - p(a, 2), x2 = p(c, 0) - p(a, 0), y2 = p(c, 1) - p(a, 1), z2 = p(c, 2) - p(a, 2);
    return [y1 * z2 - z1 * y2, z1 * x2 - x1 * z2, x1 * y2 - y1 * x2];
  };
  const edges = new Map(), first = v => v >= (nCols - 1) * nRows ? v - (nCols - 1) * nRows : v;
  let k = 0;
  for (let ci = 0; ci < nCols - 1; ci++) for (let r = 0; r < nRows - 1; r++) {
    const va = ci * nRows + r, vb = va + nRows, vc = va + 1, vd = vb + 1;
    const inWall = r < rows - 1, on = (c, row) => inWall && (field.snapped[at(c, row)] || broken?.moved[c * nRows + row]), A = on(ci, r), B = on(ci + 1, r), C = on(ci, r + 1), D = on(ci + 1, r + 1);
    if (!A && !B && !C && !D) {
      if (flip) index.set([va, vc, vb, vb, vc, vd], k); else index.set([va, vb, vc, vb, vd, vc], k);
      k += 6;
      continue;
    }
    const corners = [[va, ci, r, A], [vb, ci + 1, r, B], [vc, ci, r + 1, C], [vd, ci + 1, r + 1, D]];
    const [a, bb, cc, d] = corners, triangles = A && D && !(B && C) ? [[a, bb, d], [a, d, cc]] : [[a, bb, cc], [bb, d, cc]];
    // (All in one bowl, and one flute: only a broken edge runs through it.)
    const f0 = at(ci, r), f1 = at(ci + 1, r), alike = f => !field.snapped[f] && field.bowl[f] === field.bowl[f0] && field.flute[f] === field.flute[f0], one = inWall && alike(f0) && alike(f1) && alike(f0 + 1) && alike(f1 + 1);
    if (one) { b.bowl = field.bowl[f0]; b.flute = field.flute[f0]; }
    for (const triangle of triangles) {
      if (!one) {
        let mt = 0, my = 0;
        for (const [, col, row] of triangle) { const f = at(col, row) - side * n; mt += t[f] + (col === columns ? LENGTH : 0); my += height[f]; }
        bowlAt(mt / 3, my / 3, side, b);
      }
      let piece = 0, near = 0;
      if (broken) {
        let s = 0, level = 0, y = 0, calm = 0;
        for (let e = 0; e < 3; e++) {
          const vertex = triangle[e][0], col = triangle[e][1], f = (col % columns) * rows + triangle[e][2];
          s += broken.at[f] + (col === columns ? LENGTH : 0); near += broken.pieces[vertex] || broken.moved[vertex];
          level += broken.level[f]; calm += broken.calm[f]; y += position[vertex * 3 + 1];
        }
        if (near) piece = broken.setAt(s / 3, level / 3, y / 3, calm / 3);
      }
      const label = piece * PIECE + b.bowl * 4096 + b.flute, ids = [], face = add(triangle[0][0], triangle[1][0], triangle[2][0]);
      for (const [vertex, , , snapped] of triangle) {
        if (!snapped || !split) { ids.push(vertex); continue; }
        const entry = copy(vertex, label);
        for (let axis = 0; axis < 3; axis++) entry.n[axis] += face[axis];
        ids.push(entry.id);
      }
      if (near) for (let e = 0; e < 3; e++) {
        const v0 = triangle[e], v1 = triangle[(e + 1) % 3];
        if (!v0[3] && !v1[3]) continue;
        const f0 = first(v0[0]), f1 = first(v1[0]), key = Math.min(f0, f1) * grid + Math.max(f0, f1);
        if (!edges.has(key)) edges.set(key, []);
        edges.get(key).push({ piece, label, cell: ci, ends: f0 < f1 ? [v0, v1] : [v1, v0], forward: (f0 < f1) !== flip });
      }
      index.set(flip ? [ids[0], ids[2], ids[1]] : ids, k);
      k += 3;
    }
  }
  const sign = flip ? -1 : 1;
  for (const list of copies.values()) for (const entry of list) {
    // (Moved to a broken edge, the rock not set back there faces as it did.)
    const { vertex } = entry;
    if (broken?.moved[vertex] && !entry.piece) { entry.n = [normal[vertex * 3], normal[vertex * 3 + 1], normal[vertex * 3 + 2]]; continue; }
    // (As sharp as the arête is: a face that only bends there is lit as one.)
    const l = Math.hypot(...entry.n) * sign || 1, apart = crisp ? crisp[at(Math.floor(vertex / nRows), vertex % nRows)] : 1;
    const m = entry.n.map((v, axis) => mix(normal[vertex * 3 + axis], v / l, apart)), length = Math.hypot(...m) || 1;
    entry.n = m.map(v => v / length);
  }
  // (The closing column's copies answer to the first's triangles too.)
  for (let r = 0; r < rows; r++) {
    const first = copies.get(r), last = copies.get((nCols - 1) * nRows + r);
    for (const entry of last ?? []) { const twin = first?.find(other => other.label === entry.label); if (twin) { const m = entry.n.map((v, axis) => v + twin.n[axis]), l = Math.hypot(...m) || 1; entry.n = m.map(v => v / l); twin.n = entry.n; } }
  }
  const risers = [];
  if (broken) {
    // The broken sides.
    const away = (u, v) => Math.hypot(u[0] - v[0], u[1] - v[1], u[2] - v[2]);
    // (Copies within a few millimetres are in one place, and nothing between.)
    for (const [v, own] of copies) for (let list = v < nRows ? [...own, ...copies.get(v + (nCols - 1) * nRows) ?? []] : own, i = 1; i < list.length; i++) for (let j = 0; j < i; j++) if (away(list[i].p, list[j].p) < STEP_LEAST / 2) { list[i].p = list[j].p; break; }
    const plain = new Map(), where = (v, id) => {
      const list = copies.get(v);
      if (list) return list.find(entry => entry.piece === id)?.p ?? stands(v, id);
      if (!plain.has(v)) plain.set(v, stands(v, broken.pieces[v]));
      return plain.get(v);
    };
    for (const list of edges.values()) {
      // (Alone, the other triangle's is all rock not set back.)
      const A = list[0], B = list[1] ?? { ...A, piece: 0, label: A.label % PIECE };
      if (A.piece === B.piece) continue;
      const [p, q] = A.ends.map(end => end[0]), pa = where(p, A.piece), qa = where(q, A.piece), pb = where(B.ends[0][0], B.piece), qb = where(B.ends[1][0], B.piece), same = (u, v) => away(u, v) < 1e-5;
      if (same(pa, pb) && same(qa, qb)) continue;
      // (Wound against the triangle of A's that it joins.)
      const ring = A.forward ? [qa, pa, pb, qb] : [pa, qa, qb, pb], quad = ring.filter((v, i) => !same(v, ring[(i + 1) % 4])), [u, v, w] = quad, x = quad[3] ?? quad[0];
      const e = [0, 1, 2].map(axis => w[axis] - u[axis]), f = [0, 1, 2].map(axis => x[axis] - v[axis]), m = [e[1] * f[2] - e[2] * f[1], e[2] * f[0] - e[0] * f[2], e[0] * f[1] - e[1] * f[0]], l = Math.hypot(...m);
      const off = (v, at) => away(at, [position[v * 3], position[v * 3 + 1], position[v * 3 + 2]]), deep = off(p, pa) + off(q, qa) > off(p, pb) + off(q, qb) ? A : B;
      risers.push({ cell: A.cell, p: quad, n: m.map(k => k / (l || 1)), vertex: p, label: deep.label });
    }
    // The pieces set back, as they lie: their vertices moved, their normals
    // their own triangles'.
    const total = grid + extra.length, spots = new Float32Array(total * 3), sums = new Float32Array(total * 3), back = new Uint8Array(total);
    spots.set(position);
    for (let v = 0; v < grid; v++) if (broken.pieces[v] && !copies.has(v)) { spots.set(stands(v, broken.pieces[v]), v * 3); back[v] = 1; }
    for (const list of copies.values()) for (const entry of list) { spots.set(entry.p, entry.id * 3); if (entry.piece) back[entry.id] = 1; }
    for (let i = 0; i < index.length; i += 3) {
      const u = index[i], v = index[i + 1], w = index[i + 2];
      if (!back[u] && !back[v] && !back[w]) continue;
      const x0 = spots[u * 3], y0 = spots[u * 3 + 1], z0 = spots[u * 3 + 2], x1 = spots[v * 3] - x0, y1 = spots[v * 3 + 1] - y0, z1 = spots[v * 3 + 2] - z0, x2 = spots[w * 3] - x0, y2 = spots[w * 3 + 1] - y0, z2 = spots[w * 3 + 2] - z0;
      const x = y1 * z2 - z1 * y2, y = z1 * x2 - x1 * z2, z = x1 * y2 - y1 * x2;
      for (let k = i; k < i + 3; k++) { const o = index[k] * 3; sums[o] += x; sums[o + 1] += y; sums[o + 2] += z; }
    }
    // (The closing column's answer to the first's triangles too.)
    const join = (u, v) => { for (let axis = 0; axis < 3; axis++) sums[u * 3 + axis] = sums[v * 3 + axis] += sums[u * 3 + axis]; };
    for (let r = 0; r < nRows; r++) {
      const last = r + (nCols - 1) * nRows;
      if (!copies.has(r)) join(r, last);
      for (const entry of copies.get(last) ?? []) { const twin = copies.get(r)?.find(other => other.label === entry.label); if (twin) join(twin.id, entry.id); }
    }
    const own = id => { const x = sums[id * 3], y = sums[id * 3 + 1], z = sums[id * 3 + 2], l = Math.hypot(x, y, z) || 1; return [x / l, y / l, z / l]; };
    for (let v = 0; v < grid; v++) if (back[v]) normal.set(own(v), v * 3);
    for (const list of copies.values()) for (const entry of list) if (entry.piece) entry.n = own(entry.id);
    position.set(spots.subarray(0, grid * 3));
  }
  for (const list of copies.values()) { const { vertex, n } = list[0]; normal.set(n, vertex * 3); }
  return { index, copies, extra, risers };
}

// A chunk's triangles, its cells in bands of BAND rows, each band column by
// column: so a triangle's corners are among the last few dozen vertices the GPU
// worked out, and it works out each about once. (Column by column the whole way
// up, as the grid lies, it worked out each twice.)
const BAND = 12;
function banded(index, c0, c1, nRows) {
  const cells = nRows - 1, out = new Uint32Array((c1 - c0) * cells * 6);
  let k = 0;
  for (let r0 = 0; r0 < cells; r0 += BAND) for (let c = c0; c < c1; c++) {
    const from = (c * cells + r0) * 6, to = (c * cells + Math.min(cells, r0 + BAND)) * 6;
    out.set(index.subarray(from, to), k); k += to - from;
  }
  return out;
}
// The coarse walls the bake traces, every few of the same columns and rows,
// following the bowls' arêtes (not the flutes'). (Made once, for the view's
// meshes and the bake's.)
let coarseMade = null;
const coarseField = spacing => (coarseMade?.spacing === spacing ? coarseMade : coarseMade = { spacing, field: sampleField({ spacing, colStep: BAKE.colStep, rowStep: BAKE.wallRowStep, flutes: false, rounding: 3 }) }).field;

// The view's meshes: each wall in chunks of CHUNK columns, and the floor.
// Columns every `spacing` metres round the loop.
export function buildCanyon({ spacing = GRID.column, chunk = 48, eroded = null, breaks = true } = {}) {
  const columns = Math.round(LENGTH / spacing), field = eroded?.field ?? sampleField({ spacing }), coarse = coarseField(spacing);
  const { sides, floor, nCols, nRows, bakePlace } = evaluate({ columns, eroded, field, coarse });
  const walls = [], vertices = [], measured = measureEdges(field, eroded?.recession);
  for (let side = 0; side < 2; side++) {
    const { position, bake } = sides[side], normal = gridNormals(position, nCols, nRows, side === 1);
    const broken = breaks ? breakWall(field, side, position, normal, nCols, nRows) : null;
    const { index, copies, extra, risers } = followEdges(field, side, position, normal, nCols, nRows, true, broken, measured.crisp);
    // Each copy of a vertex on an arête reads the light of its own side.
    const lines = gridLines(columns, BAKE);
    const lit = (vertex, label) => {
      const [bc, fc] = cellOf(lines.cols, Math.floor(vertex / nRows)), [br, fr] = cellOf(lines.keys, vertex % nRows);
      return bakePlace(side, bc, br, fc, fr, bowlIn(label));
    };
    for (const list of copies.values()) bake.set(lit(list[0].vertex, list[0].label), list[0].vertex * 3);
    for (let c0 = 0; c0 < nCols - 1; c0 += chunk) {
      const c1 = Math.min(nCols - 1, c0 + chunk), from = c0 * nRows, to = (c1 + 1) * nRows, plain = to - from;
      // The chunk's own triangles, and the copies they use after its grid.
      const own = new Map(), used = [], triangles = banded(index, c0, c1, nRows);
      for (let i = 0; i < triangles.length; i++) {
        const id = triangles[i];
        if (id < nCols * nRows) { triangles[i] = id - from; continue; }
        if (!own.has(id)) { own.set(id, plain + used.length); used.push(extra[id - nCols * nRows]); }
        triangles[i] = own.get(id);
      }
      // And the broken sides of its blocks, after those.
      const steps = risers.filter(riser => riser.cell >= c0 && riser.cell < c1), start = plain + used.length;
      const corners = steps.flatMap(riser => riser.p.map(p => ({ p, n: riser.n, vertex: riser.vertex, label: riser.label })));
      const quads = [];
      for (let i = 0, v = start; i < steps.length; v += steps[i++].p.length) { quads.push(v, v + 1, v + 2); if (steps[i].p.length === 4) quads.push(v, v + 2, v + 3); }
      const indexed = new Uint32Array(triangles.length + quads.length);
      indexed.set(triangles); indexed.set(quads, triangles.length);
      // (How sharp its arête is, and the light's four points round it, in whatever
      // bowls they lie.)
      const apart = v => { const ci = Math.floor(v / nRows), j = v % nRows, [bc, fc] = cellOf(lines.cols, ci), [br, fr] = cellOf(lines.keys, j); return [j < field.rows ? measured.sharp[side * field.columns * field.rows + (ci % field.columns) * field.rows + j] : 1, (side * lines.cols.length + bc) * lines.keys.length + br, fc, fr]; };
      const ends = [...used, ...corners], extended = (array, size, values) => { const out = new Float32Array((plain + ends.length) * size); out.set(array.subarray(from * size, to * size)); ends.forEach((entry, i) => out.set(values(entry), (plain + i) * size)); return out; };
      const geometry = geometryFrom(extended(position, 3, entry => entry.p), extended(normal, 3, entry => entry.n), extended(bake, 3, entry => lit(entry.vertex, entry.label)), indexed, `${side ? 'Right' : 'Left'} wall ${c0}`);
      geometry.userData.span = [c0 / columns * LENGTH, c1 / columns * LENGTH];
      vertices.push(i => apart(i < plain ? i + from : ends[i - plain].vertex));
      walls.push(geometry);
    }
  }
  // The vertices that read less than all four coarse ones round them: their
  // places and what they read, how sharp it is there and what they would read if
  // it were not, for the bake (edgeLight), which each finds by
  // its number there, negative.
  const edges = [], sharp = [];
  walls.forEach((geometry, i) => {
    const p = geometry.attributes.position, b = geometry.attributes.bake;
    for (let v = 0; v < p.count; v++) if (b.getX(v) % 16 !== 15) { edges.push(p.getX(v), p.getY(v), p.getZ(v), b.getX(v)); sharp.push(...vertices[i](v)); b.setXYZ(v, -sharp.length / 4, 0, 0); }
  });
  const floorRows = ROWS.floor + 1;
  const sand = geometryFrom(floor.position, gridNormals(floor.position, nCols, floorRows, true), floor.bake, gridIndex(nCols, floorRows, true), 'Sand');
  return { walls, floor: sand, edges: { at: new Float32Array(edges), sharp: new Float32Array(sharp) }, columns, rows: nRows };
}

// The normals of the bake's points beside an arête, from the fine walls: the
// mean of the fine triangles near each that lie wholly in its bowl. (From the
// coarse points alone, a face of a fin one or two of them wide had none of its
// own, or one mixed from the faces either side: it was lit in bars.)
function fineNormals({ field, recession }, side, normal, bowl, coarse, cols, wallRows, nCols, nRows) {
  const { columns, rows } = field, n = columns * rows, o = side * n, c = {}, sign = side ? -1 : 1;
  const at = (ci, j) => o + ((ci % columns + columns) % columns) * rows + j;
  const point = (ci, j) => {
    const k = at(ci, j), i = k - o, back = recession[k], u = field.centre[i] + (side ? field.right[i] + back : -field.left[i] - back);
    centre(field.t[k] + field.along[k], c);
    return [c.x + c.nx * u, field.height[k] + field.up[k], c.z + c.nz * u];
  };
  for (let a = 0; a < nCols; a++) for (let j = 1; j < coarse.rows - 1; j++) {
    const v = a * nRows + j, own = bowl[v];
    if (own < 0) continue;
    // (Only where another bowl is near.)
    const k = side * coarse.columns * coarse.rows + (a % coarse.columns) * coarse.rows + j;
    let edge = coarse.snapped[k];
    for (const [da, dj] of [[1, 0], [-1, 0], [0, 1], [0, -1]]) if (coarse.bowl[side * coarse.columns * coarse.rows + ((a + da + coarse.columns) % coarse.columns) * coarse.rows + j + dj] !== own) edge = 1;
    if (!edge) continue;
    const ci = cols[a], r = wallRows[j], sum = [0, 0, 0];
    for (let dc = -2; dc < 2; dc++) for (let dr = -3; dr < 3; dr++) {
      const r0 = r + dr;
      if (r0 < 0 || r0 + 1 >= rows) continue;
      const corners = [[ci + dc, r0], [ci + dc + 1, r0], [ci + dc, r0 + 1], [ci + dc + 1, r0 + 1]];
      for (const [x, y, z] of [[0, 1, 2], [1, 3, 2]]) {
        const tri = [corners[x], corners[y], corners[z]];
        if (tri.some(([q, w]) => field.bowl[at(q, w)] !== own)) continue;
        const [A, B, C] = tri.map(([q, w]) => point(q, w));
        const e = [B[0] - A[0], B[1] - A[1], B[2] - A[2]], f = [C[0] - A[0], C[1] - A[1], C[2] - A[2]];
        sum[0] += e[1] * f[2] - e[2] * f[1]; sum[1] += e[2] * f[0] - e[0] * f[2]; sum[2] += e[0] * f[1] - e[1] * f[0];
      }
    }
    const l = Math.hypot(...sum);
    if (l > 1e-9) for (let axis = 0; axis < 3; axis++) normal[v * 3 + axis] = sum[axis] / l * sign;
  }
}

// The bake's meshes: the same walls every few columns and rows (BAKE), one
// geometry per wall, their edges on the bowls' arêtes. The points the bake
// traces from are theirs, walls then sand, column by column, but for those on
// an arête: each of these is traced from a third of the way to a neighbour in
// its own bowl, so that every point's light is that of one face of the rock.
// (From where it lay before it was moved, the mesh, cutting straight across
// the hollow, covered it.) `points`: their positions and normals (between neighbours in the same
// bowl), and each one's bowl, which the bake's smoothing keeps to, as far as the
// arêtes are sharp. `columns`
// and `rows` give the grids' sizes.
export function buildBakeProxy({ spacing = GRID.column, eroded = null } = {}) {
  const columns = Math.round(LENGTH / spacing), field = coarseField(spacing);
  const { sides, floor, nCols, nRows } = evaluate({ columns, eroded, field, coarse: field, steps: BAKE });
  const points = { position: [], normal: [], bowl: [] }, { cols, wallRows } = gridLines(columns, BAKE), fine = eroded ? measureEdges(eroded.field, eroded.recession) : null;
  const walls = sides.map(({ position, bake }, side) => {
    const flip = side === 1, smooth = gridNormals(position, nCols, nRows, flip), { index } = followEdges(field, side, position, smooth.slice(), nCols, nRows, false);
    const own = position.slice(), bowl = new Float32Array(nCols * nRows).fill(-1), n = field.columns * field.rows, around = nCols - 1;
    const bowlAtPoint = (ci, j) => { const k = (ci % around) * field.rows + j; return field.weight[k] < .02 ? -1 : field.bowl[side * n + k]; };
    for (let ci = 0; ci < nCols; ci++) for (let j = 0; j < field.rows; j++) bowl[ci * nRows + j] = bowlAtPoint(ci, j);
    for (let ci = 0; ci < nCols; ci++) for (let j = 1; j < field.rows - 1; j++) {
      const k = side * n + (ci % around) * field.rows + j, v = ci * nRows + j;
      if (!field.snapped[k]) continue;
      // Its nearest neighbour inside the bowl, along the canyon or up it.
      let to = -1, plain = 0;
      for (const [dc, dj] of [[1, 0], [-1, 0], [0, 1], [0, -1]]) {
        const c2 = (ci + dc + around) % around, j2 = j + dj;
        if (bowlAtPoint(c2, j2) !== bowl[v]) continue;
        const inside = field.snapped[side * n + c2 * field.rows + j2] ? 1 : 2;
        if (inside > plain) { plain = inside; to = c2 * nRows + j2; }
      }
      if (to >= 0) for (let axis = 0; axis < 3; axis++) own[v * 3 + axis] += (position[to * 3 + axis] - position[v * 3 + axis]) * .35;
    }
    const pointNormal = gridNormals(own, nCols, nRows, flip, bowl);
    if (eroded) fineNormals(eroded, side, pointNormal, bowl, field, cols, wallRows, nCols, nRows);
    // (Where the bowls only bend into one another, as both lie; and how far they
    // do after the bowl's number, for the bake.)
    for (let ci = 0; ci < nCols; ci++) for (let j = 0; j < field.rows; j++) {
      const v = ci * nRows + j, sharp = fine ? fine.sharp[side * eroded.field.columns * eroded.field.rows + (cols[ci] % eroded.field.columns) * eroded.field.rows + wallRows[j]] : 1;
      if (bowl[v] < 0 || sharp >= 1) continue;
      let l = 0;
      for (let axis = 0; axis < 3; axis++) { const k = v * 3 + axis; pointNormal[k] = mix(smooth[k], pointNormal[k], sharp); l += pointNormal[k] ** 2; }
      for (let axis = 0; axis < 3; axis++) pointNormal[v * 3 + axis] /= Math.sqrt(l) || 1;
      bowl[v] += (1 - sharp) * .9;
    }
    points.position.push(own); points.bowl.push(bowl); points.normal.push(pointNormal);
    return geometryFrom(position, smooth, bake, index, `Bake wall ${side}`);
  });
  const floorRows = ROWS.floor + 1, floorNormal = gridNormals(floor.position, nCols, floorRows, true);
  points.position.push(floor.position); points.normal.push(floorNormal); points.bowl.push(new Float32Array(floorNormal.length / 3).fill(-1));
  return {
    walls, floor: geometryFrom(floor.position, floorNormal, floor.bake, gridIndex(nCols, floorRows, true), 'Bake sand'),
    points, columns: nCols, rows: { wall: nRows, floor: floorRows }
  };
}

// The sand again, at half its spacing each way, for what bends its vertices
// (ball.js): the same surface, its points between the sand's own.
export function refineFloor(floor, { spacing = GRID.column } = {}) {
  const columns = Math.round(LENGTH / spacing), lines = gridLines(columns, BAKE), bakeCols = lines.cols.length, bakeRows = lines.keys.length, bakeFloor = ROWS.floor + 1, rows = ROWS.floor + 1, p = floor.attributes.position.array, q = floor.attributes.normal.array;
  const nCols = columns * 2 + 1, nRows = ROWS.floor * 2 + 1, position = new Float32Array(nCols * nRows * 3), normal = new Float32Array(nCols * nRows * 3), bake = new Float32Array(nCols * nRows * 3);
  for (let i = 0; i < nCols; i++) {
    const c = i / 2, c0 = Math.min(columns - 1, Math.floor(c)), fc = c - c0, [bc, bf] = cellOf(lines.cols, c);
    for (let j = 0; j < nRows; j++) {
      const r = j / 2, r0 = Math.min(ROWS.floor - 1, Math.floor(r)), fr = r - r0, v = (i * nRows + j) * 3, a = (c0 * rows + r0) * 3, b = a + rows * 3;
      const between = (list, k) => mix(mix(list[a + k], list[b + k], fc), mix(list[a + 3 + k], list[b + 3 + k], fc), fr);
      for (let k = 0; k < 3; k++) { position[v + k] = between(p, k); normal[v + k] = between(q, k); }
      bake.set([(2 * bakeCols * bakeRows + bc * bakeFloor + r0) * 16 + 15, bf, fr], v);
    }
  }
  return { geometry: geometryFrom(position, normal, bake, gridIndex(nCols, nRows, true), 'Sand, finer'), columns: columns * 2, rows: nRows };
}

// The stones: what has come off the walls and what the floods have left, in
// heaps at the walls' feet here and there, half sunk in the sand: a block or
// two a forearm long, and a scatter of smaller ones down to a fist. A geometry
// to every few metres of the canyon, in the rock's own material, each lit by the bake's light on the
// sand where it lies.
const GRAVEL = { bars: 24, stones: 420, pieces: 24 };
export function buildStones({ spacing = GRID.column, eroded = null, heaps = 15, seed = 23 } = {}) {
  const columns = Math.round(LENGTH / spacing), lines = gridLines(columns, BAKE), bakeCols = lines.cols.length, bakeRows = lines.keys.length, bakeFloor = ROWS.floor + 1;
  const random = randomSeed(seed), between = (a, b) => a + (b - a) * random(), slotHere = wornSlot(eroded), c = {}, s = {};
  const blocks = Array.from({ length: 5 }, () => stone(random, 5)), pebbles = Array.from({ length: 6 }, () => stone(random, 1)), chips = Array.from({ length: 6 }, () => stone(random, 0)), pieces = Array.from({ length: GRAVEL.pieces }, () => ({ position: [], normal: [], bake: [], tone: [] }));
  const lay = (t, side, inward, size) => {
    const { position, normal, bake, tone } = pieces[Math.floor(wrap(t) / LENGTH * GRAVEL.pieces) % GRAVEL.pieces];
    slotHere(t, .05, s); centre(t, c);
    const u = s.centre + (side ? s.right - inward : -s.left + inward), from = s.centre - s.left - .25, to = s.centre + s.right + .25;
    const across = Math.min(ROWS.floor - .001, Math.max(0, (u - from) / (to - from) * ROWS.floor)), below = Math.floor(across), [bc, fc] = cellOf(lines.cols, (t - Math.floor(t / LENGTH) * LENGTH) / LENGTH * columns);
    const place = [(2 * bakeCols * bakeRows + bc * bakeFloor + below) * 16 + 15, fc, across - below];
    const ground = floorHeight(t, u, s), shapes = size > .12 ? blocks : size > .075 ? pebbles : chips, shape = shapes[Math.floor(random() * shapes.length)], turn = between(0, Math.PI * 2), tip = between(-.5, .5), cos = Math.cos(turn), sin = Math.sin(turn), ct = Math.cos(tip), st = Math.sin(tip);
    const rotate = (x, y, z) => { const y1 = y * ct - z * st, z1 = y * st + z * ct; return [x * cos + z1 * sin, y1, z1 * cos - x * sin]; };
    // (Its shade: the small ones nearly black to brown, the blocks nearer the rock.)
    const X = c.x + c.nx * u, Z = c.z + c.nz * u, sunk = size * between(.12, .32), own = size > .12 ? 1.3 + .5 * Math.abs(Math.sin(X * 91.7 + Z * 53.1)) : Math.abs(Math.sin(X * 917.3 + Z * 531.9)) ** 2 + Math.max(0, size - .05) * 4;
    for (let i = 0; i < shape.position.length; i += 3) {
      const p = rotate(shape.position[i], shape.position[i + 1], shape.position[i + 2]), n = rotate(shape.normal[i], shape.normal[i + 1], shape.normal[i + 2]);
      position.push(X + p[0] * size, ground + p[1] * size + size * .4 - sunk, Z + p[2] * size); normal.push(...n); bake.push(...place); tone.push(own);
    }
  };
  for (let heap = 0; heap < heaps; heap++) {
    const t0 = between(0, LENGTH), side = random() < .5 ? 0 : 1, long = between(.5, 1.9), big = random() < .6 ? Math.floor(between(1, 4)) : 0;
    for (let k = 0; k < big; k++) lay(t0 + between(-long, long) * .6, side, between(.05, .35), between(.16, .42));
    const many = Math.floor(between(10, 34));
    for (let k = 0; k < many; k++) lay(t0 + (between(-1, 1) + between(-1, 1)) * long, side, between(.02, .3) + random() ** 2 * .5, between(.03, .05) + random() ** 3 * .13);
  }
  // And a few pebbles strewn anywhere along the walls.
  for (let k = 0; k < 160; k++) lay(between(0, LENGTH), random() < .5 ? 0 : 1, random() ** 2 * .9, between(.015, .04));
  // The gravel the floods drop: in bars a few metres long, most of it along
  // their middle, pebbles and chips of the walls from a fingernail to a few
  // centimetres, the small far the most; and bare sand between the bars.
  for (let bar = 0; bar < GRAVEL.bars; bar++) {
    const t0 = (bar + between(.1, .9)) / GRAVEL.bars * LENGTH, long = between(.7, 2), at = between(.25, .75), thick = Math.floor(GRAVEL.stones * between(.35, 1));
    for (let k = 0; k < thick; k++) {
      const t = t0 + (between(-1, 1) + between(-1, 1)) * long;
      slotHere(t, .05, s);
      lay(t, 0, (at + (between(-1, 1) + between(-1, 1)) * .22) * (s.left + s.right), .018 + random() ** 4 * .075);
    }
  }
  return pieces.map(({ position, normal, bake, tone }, n) => {
    const geometry = geometryFrom(new Float32Array(position), new Float32Array(normal), new Float32Array(bake), Uint32Array.from({ length: position.length / 3 }, (_, i) => i), `Stones ${n}`);
    geometry.setAttribute('tone', new Float32BufferAttribute(tone, 1));
    geometry.userData.span = [n / GRAVEL.pieces * LENGTH, (n + 1) / GRAVEL.pieces * LENGTH];
    return geometry;
  }).filter(geometry => geometry.index.count);
}
// A stone: a ball of rock about a metre across, broken along half a dozen
// planes and worn a little; its triangles, smooth across a worn corner and
// sharp along a broken edge.
function stone(random, detail) {
  const between = (a, b) => a + (b - a) * random(), noise = createNoise(Math.floor(random() * 1e6));
  const ball = new IcosahedronGeometry(.5, detail), p = ball.attributes.position, stretch = [between(.8, 1.15), between(.5, .8), between(.7, 1)];
  const planes = Array.from({ length: 7 }, () => { const a = between(0, Math.PI * 2), z = between(-1, 1), r = Math.sqrt(1 - z * z); return [r * Math.cos(a), z, r * Math.sin(a), between(.27, .4)]; });
  for (let i = 0; i < p.count; i++) {
    let x = p.getX(i), y = p.getY(i), z = p.getZ(i);
    for (const [a, b, c, d] of planes) { const over = x * a + y * b + z * c - d; if (over > 0) { x -= a * over; y -= b * over; z -= c * over; } }
    const bump = 1 + .05 * noise(x * 3.1, y * 3.1, z * 3.1) + .025 * noise(x * 9, y * 9, z * 9);
    p.setXYZ(i, x * bump * stretch[0], y * bump * stretch[1], z * bump * stretch[2]);
  }
  const creased = toCreasedNormals(ball, .5);
  return { position: creased.attributes.position.array, normal: creased.attributes.normal.array };
}
