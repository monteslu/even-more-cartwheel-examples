// The launcher logo (art/logo.png) in the game's ASCII look: the name set in Fira Sans Bold is the "scene", and the
// ASCII renderer's cell rule (src/ascii.c) draws it in Fira Mono characters. Each cell samples six regions (two
// columns, three rows); a flat cell takes a character from the density ramp by its brightness, a cell an edge
// crosses takes the shape character (SHAPES) whose six region coverages fit best. Each character takes the neon hue
// of the game's materials (stone cyan, steel violet, target pink, src/view.c neon()) across the name, then the
// glow of the ASCII pass round it, over a transparent background. ImageMagick sets the type; the rest is here.
//   node games/detexto/tools/make-logo.mjs <out.png>
import { spawnSync } from 'node:child_process';
import { mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const HERE = dirname(fileURLToPath(import.meta.url));
const GAME = resolve(HERE, '..');
const MONO = join(GAME, 'assets', 'fonts', 'FiraMono-Regular.ttf');
const SANS = resolve(GAME, '..', '..', 'deps', 'cartwheel-engine', 'samples', 'ui_assets', 'fonts', 'FiraSans-Bold.ttf');
const out = process.argv[2] ? resolve(process.argv[2]) : join(GAME, 'art', 'logo.png');

// the same tables as src/ascii.c
const RAMP = ' .:-=+*#%@';
const SHAPES = '.,:;\'`"-_=+*^~|/\\()[]{}<>!?lLJT7YVvo';
const FLAT = 0.45, CONTRAST = 2.0, FLOOR = 0.05;
// the cell: Fira Mono's advance is 0.6 em and its line (ascent + descent) 1.21 em
const CH = 30, PT = CH / 1.21, CW = Math.round(PT * 0.6);
const COLS = 150, ROWS = 25, PAD = 3; // the grid, and the cells of glow room kept round the name
const W = COLS * CW, H = ROWS * CH;

function magick(args) {
  const r = spawnSync('magick', args, { maxBuffer: 1 << 30 });
  if (r.status !== 0) throw new Error(`magick ${args.slice(0, 4).join(' ')}: ${r.stderr}`);
  return r.stdout;
}
const esc = (c) => (c === '%' ? '%%' : c === '\\' ? '\\\\' : c === '@' ? '\\@' : c);

// the glyphs: printable ASCII, one cell each, anti-aliased coverage 0..1 (row 0 the top), at an 8x raster for the
// shape vectors and at the cell size for drawing
function atlas(cw, ch, pt) {
  const args = ['-size', `${cw * 95}x${ch}`, 'xc:black', '-font', MONO, '-pointsize', String(pt), '-fill', 'white'];
  for (let i = 1; i < 95; i++) args.push('-annotate', `+${i * cw}+${Math.round(pt * 0.94)}`, esc(String.fromCharCode(32 + i)));
  const raw = magick([...args, '-depth', '8', 'gray:-']);
  return (i, x, y) => raw[y * cw * 95 + i * cw + x] / 255;
}
const big = atlas(CW * 8, CH * 8, PT * 8), small = atlas(CW, CH, PT);

// six region coverages per glyph, normalized so the inkiest region of any glyph is 1
const vec = [];
let vmax = 0;
for (let i = 0; i < 95; i++) {
  const v = [];
  for (let r = 0; r < 6; r++) {
    const xa = (r & 1) * CW * 4, ya = (r >> 1) * Math.round(CH * 8 / 3), yb = ((r >> 1) + 1) * Math.round(CH * 8 / 3);
    let s = 0;
    for (let y = ya; y < Math.min(yb, CH * 8); y++) for (let x = xa; x < xa + CW * 4; x++) s += big(i, x, y);
    v.push(s / (CW * 4 * (yb - ya)));
    vmax = Math.max(vmax, v[r]);
  }
  vec.push(v);
}
for (const v of vec) for (let r = 0; r < 6; r++) v[r] /= vmax;
const shapeIds = [...SHAPES].map((c) => c.charCodeAt(0) - 32);

// the scene: the name, white on black, lit from above (brighter at the top of each letter, so the flat cells
// inside run down the ramp)
const sceneW = W * 1, sceneH = H * 1;
const scene = magick(['-background', 'black', '-fill', 'white', '-font', SANS, '-pointsize', '400', '-kerning', '40', 'label:DETEXTO',
  '-trim', '+repage', '-resize', `${sceneW - 2 * PAD * CW}x${sceneH - 2 * PAD * CH}`, '-gravity', 'center', '-extent', `${sceneW}x${sceneH}`, '-depth', '8', 'gray:-']);
// the name's own extent, for the light and the hue
let top = sceneH, bot = 0, left = sceneW, right = 0;
for (let y = 0; y < sceneH; y++) for (let x = 0; x < sceneW; x += 2) if (scene[y * sceneW + x] > 127) {
  top = Math.min(top, y), bot = Math.max(bot, y), left = Math.min(left, x), right = Math.max(right, x);
}
const light = (y) => 1.0 - 0.55 * Math.min(1, Math.max(0, (y - top) / (bot - top)));
const at = (x, y) => (x < 0 || y < 0 || x >= sceneW || y >= sceneH ? 0 : scene[y * sceneW + x] / 255);

// the cells
const glyph = new Int16Array(COLS * ROWS), bright = new Float32Array(COLS * ROWS);
for (let cy = 0; cy < ROWS; cy++) for (let cx = 0; cx < COLS; cx++) {
  const v = [];
  for (let r = 0; r < 6; r++) {
    const x0 = cx * CW + (r & 1) * CW / 2, y0 = cy * CH + (r >> 1) * CH / 3;
    let s = 0, n = 0;
    for (let y = y0; y < y0 + CH / 3; y += 2) for (let x = x0; x < x0 + CW / 2; x += 2) { s += at(Math.floor(x), Math.floor(y)) * light(y); n++; }
    v.push(s / n);
  }
  const m = Math.max(...v), mn = Math.min(...v), mean = v.reduce((a, b) => a + b, 0) / 6;
  let g = 0;
  if (m > FLOOR && m - mn <= FLAT * m) g = RAMP.charCodeAt(Math.min(RAMP.length - 1, Math.floor(mean * RAMP.length))) - 32;
  else if (m > FLOOR) {
    const w = v.map((x) => Math.pow(x / m, CONTRAST) * m);
    let best = 1e9;
    for (const i of shapeIds) {
      const d = vec[i].reduce((a, x, r) => a + (w[r] - x) ** 2, 0);
      if (d < best) best = d, g = i;
    }
  }
  glyph[cy * COLS + cx] = g;
  bright[cy * COLS + cx] = 0.35 + 0.65 * Math.min(1, m * 1.4);
}

// the hue across the name: the game's stone cyan, steel violet and target pink (src/view.c neon())
const HUES = [[0.15, 0.85, 1.0], [0.68, 0.38, 1.0], [1.0, 0.3, 0.85]];
function hue(x) {
  const t = Math.min(1, Math.max(0, (x - left) / (right - left))) * (HUES.length - 1), i = Math.min(HUES.length - 2, Math.floor(t)), f = t - i;
  return HUES[i].map((a, k) => a + (HUES[i + 1][k] - a) * f);
}

// draw: each character in its colour, then the glow (the bright characters blurred over about two cells) under it
const ink = new Float32Array(W * H * 3);
for (let cy = 0; cy < ROWS; cy++) for (let cx = 0; cx < COLS; cx++) {
  const g = glyph[cy * COLS + cx];
  if (!g) continue;
  const b = bright[cy * COLS + cx], h = hue(cx * CW + CW / 2);
  for (let y = 0; y < CH; y++) for (let x = 0; x < CW; x++) {
    // a little bolder, as the game's atlas: thin strokes glow too faintly
    const c = Math.max(small(g, x, y), x > 0 ? small(g, x - 1, y) * 0.8 : 0);
    if (!c) continue;
    const p = ((cy * CH + y) * W + cx * CW + x) * 3;
    for (let k = 0; k < 3; k++) ink[p + k] = Math.max(ink[p + k], h[k] * b * c);
  }
}
function blur(src, rx, ry) {
  const tmp = new Float32Array(src.length), dst = new Float32Array(src.length);
  for (let pass = 0; pass < 3; pass++) {
    const a = pass ? dst : src;
    for (let y = 0; y < H; y++) for (let k = 0; k < 3; k++) {
      let s = 0;
      for (let x = -rx; x <= rx; x++) s += x >= 0 && x < W ? a[(y * W + x) * 3 + k] : 0;
      for (let x = 0; x < W; x++) {
        tmp[(y * W + x) * 3 + k] = s / (2 * rx + 1);
        const xo = x - rx, xi = x + rx + 1;
        if (xo >= 0) s -= a[(y * W + xo) * 3 + k];
        if (xi < W) s += a[(y * W + xi) * 3 + k];
      }
    }
    for (let x = 0; x < W; x++) for (let k = 0; k < 3; k++) {
      let s = 0;
      for (let y = -ry; y <= ry; y++) s += y >= 0 && y < H ? tmp[(y * W + x) * 3 + k] : 0;
      for (let y = 0; y < H; y++) {
        dst[(y * W + x) * 3 + k] = s / (2 * ry + 1);
        const yo = y - ry, yi = y + ry + 1;
        if (yo >= 0) s -= tmp[(yo * W + x) * 3 + k];
        if (yi < H) s += tmp[(yi * W + x) * 3 + k];
      }
    }
  }
  return dst;
}
const near = blur(ink, Math.round(CW * 0.7), Math.round(CH * 0.35)), far = blur(ink, CW * 2, CH);

// light over a transparent background: alpha is the brightest channel, the colour that light divided by it
const rgba = Buffer.alloc(W * H * 4);
for (let i = 0; i < W * H; i++) {
  const c = [0, 1, 2].map((k) => Math.min(1, ink[i * 3 + k] * 1.25 + near[i * 3 + k] * 1.1 + far[i * 3 + k] * 0.9));
  const a = Math.max(...c);
  for (let k = 0; k < 3; k++) rgba[i * 4 + k] = a > 0 ? Math.round((c[k] / a) * 255) : 0;
  rgba[i * 4 + 3] = Math.round(a * 255);
}
const tmpd = mkdtempSync(join(dirname(out), '.logo-'));
try {
  writeFileSync(join(tmpd, 'logo.rgba'), rgba);
  // trimmed to the glow (alpha above 1/255), with the cells of room PAD gave kept by the trim's own border
  magick(['-size', `${W}x${H}`, '-depth', '8', `rgba:${join(tmpd, 'logo.rgba')}`, '-bordercolor', 'none', '-border', '0', '-trim', '+repage',
    '-bordercolor', 'none', '-border', '8', '-define', 'png:color-type=6', out]);
} finally {
  rmSync(tmpd, { recursive: true, force: true });
}
const id = magick(['identify', '-format', '%w x %h', out]).toString();
console.log(`${out}: ${id}`);
