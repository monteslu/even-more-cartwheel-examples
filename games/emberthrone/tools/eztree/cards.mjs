// Leaf/needle card compositor: builds one RGBA foliage card from sprites cut out of CC0 atlases.
// The card is laid out for ez-tree leaf quads: stem at bottom-centre, foliage grows upward (uv v=0 bottom).
// Recipe shape (JSON):
// { size, sources: { name: { diff, alpha } }, sprites: { id: { src, rect:[x,y,w,h], base:[x,y], tip:[x,y] } },
//   grade: { sat, tint:[r,g,b], gain, gamma }, place: [ { sprite, at:[x,y] (0..1, y up), angle (deg, 0=up, +=clockwise), len (0..1 of card), flip, shade } ] }
import sharp from 'sharp';
import path from 'node:path';

const cache = new Map();
async function loadSrc(dir, s) {
  const key = s.diff + '|' + s.alpha;
  if (cache.has(key)) return cache.get(key);
  const d = sharp(path.resolve(dir, s.diff));
  const meta = await d.metadata();
  const rgb = await d.removeAlpha().raw().toBuffer();
  const al = s.alpha
    ? await sharp(path.resolve(dir, s.alpha)).removeAlpha().greyscale().resize(meta.width, meta.height).raw().toBuffer()
    : await sharp(path.resolve(dir, s.diff)).ensureAlpha().extractChannel(3).raw().toBuffer();
  const v = { w: meta.width, h: meta.height, rgb, al };
  cache.set(key, v);
  return v;
}

/** Cut a sprite: keep only the largest alpha-connected component inside rect (drops neighbouring atlas islands). */
function cutSprite(src, rect) {
  const [rx, ry, rw, rh] = rect;
  const n = rw * rh, lab = new Int32Array(n).fill(-1), sizes = [];
  const A = (x, y) => src.al[(ry + y) * src.w + rx + x];
  for (let i = 0; i < n; i++) {
    if (lab[i] >= 0 || A(i % rw, (i / rw) | 0) < 24) continue;
    const id = sizes.length; let c = 0; const st = [i]; lab[i] = id;
    while (st.length) {
      const p = st.pop(); c++; const x = p % rw, y = (p / rw) | 0;
      for (let dy = -2; dy <= 2; dy++) for (let dx = -2; dx <= 2; dx++) {
        const nx = x + dx, ny = y + dy; if (nx < 0 || ny < 0 || nx >= rw || ny >= rh) continue;
        const q = ny * rw + nx; if (lab[q] < 0 && A(nx, ny) >= 24) { lab[q] = id; st.push(q); }
      }
    }
    sizes.push(c);
  }
  const best = sizes.indexOf(Math.max(...sizes));
  const rgba = new Float32Array(n * 4);
  for (let i = 0; i < n; i++) {
    const x = i % rw, y = (i / rw) | 0, si = ((ry + y) * src.w + rx + x);
    rgba[i * 4] = src.rgb[si * 3] / 255; rgba[i * 4 + 1] = src.rgb[si * 3 + 1] / 255; rgba[i * 4 + 2] = src.rgb[si * 3 + 2] / 255;
    rgba[i * 4 + 3] = lab[i] === best ? src.al[si] / 255 : 0;
  }
  return { w: rw, h: rh, rgba };
}

function sample(sp, x, y) {
  // bilinear, premultiplied
  const x0 = Math.floor(x), y0 = Math.floor(y), fx = x - x0, fy = y - y0, out = [0, 0, 0, 0];
  for (const [dx, dy, wt] of [[0, 0, (1 - fx) * (1 - fy)], [1, 0, fx * (1 - fy)], [0, 1, (1 - fx) * fy], [1, 1, fx * fy]]) {
    const xx = x0 + dx, yy = y0 + dy; if (xx < 0 || yy < 0 || xx >= sp.w || yy >= sp.h || wt === 0) continue;
    const i = (yy * sp.w + xx) * 4, a = sp.rgba[i + 3] * wt;
    out[0] += sp.rgba[i] * a; out[1] += sp.rgba[i + 1] * a; out[2] += sp.rgba[i + 2] * a; out[3] += a;
  }
  return out;
}

function grade(c, g) {
  let [r, gg, b] = c;
  const l = 0.2126 * r + 0.7152 * gg + 0.0722 * b, s = g.sat ?? 1;
  r = l + (r - l) * s; gg = l + (gg - l) * s; b = l + (b - l) * s;
  const t = g.tint ?? [1, 1, 1], k = g.gain ?? 1, ga = g.gamma ?? 1;
  return [r * t[0] * k, gg * t[1] * k, b * t[2] * k].map(v => Math.pow(Math.min(1, Math.max(0, v)), ga));
}

/**
 * @param {object} recipe
 * @param {string} dir base dir for source paths
 * @param {string} outPng
 */
export async function buildCard(recipe, dir, outPng) {
  const N = recipe.size ?? 1024;
  const acc = new Float32Array(N * N * 4);
  const sprites = {};
  for (const [id, s] of Object.entries(recipe.sprites)) sprites[id] = { ...s, cut: cutSprite(await loadSrc(dir, recipe.sources[s.src]), s.rect) };
  // expand seeded scatters: { scatter: { sprites:[ids], n, seed, x:[lo,hi], y:[lo,hi], angle:[lo,hi], len:[lo,hi], shade:[lo,hi], outward } }
  const places = [];
  for (const p of recipe.place) {
    if (!p.scatter) { places.push(p); continue; }
    const sc = p.scatter, r = rng(sc.seed ?? 1), L = (a) => a[0] + (a[1] - a[0]) * r();
    for (let i = 0; i < sc.n; i++) {
      // redraw until the placed sprite stays inside the card (a clipped sprite leaves a straight, card-revealing edge)
      for (let tries = 0; ; tries++) {
      const at = [L(sc.x), L(sc.y)];
      // "outward": aim sprites away from the card stem so the clump grows from the bottom-centre
      let angle = L(sc.angle);
      if (sc.outward) angle += Math.atan2(at[0] - 0.5, Math.max(0.3, at[1])) * 180 / Math.PI * sc.outward;
      const cand = { sprite: sc.sprites[Math.floor(r() * sc.sprites.length)], at, angle, len: L(sc.len), flip: r() < 0.5, shade: L(sc.shade ?? [1, 1]), width: sc.width ? L(sc.width) : 1 };
      if (clipFrac(sprites[cand.sprite], cand) < 0.002 || tries > 200) { places.push(cand); break; }
      }
    }
  }
  for (const p of places) {
    const s = sprites[p.sprite], sp = s.cut;
    const bx = s.base[0] - s.rect[0], by = s.base[1] - s.rect[1], tx = s.tip[0] - s.rect[0], ty = s.tip[1] - s.rect[1];
    const sl = Math.hypot(tx - bx, ty - by), ax = (tx - bx) / sl, ay = (ty - by) / sl; // source axis (image space, y down)
    const px = -ay, py = ax; // source perpendicular
    const L = p.len * N, k = sl / L; // source px per card px
    const ang = (p.angle ?? 0) * Math.PI / 180;
    const dax = Math.sin(ang), day = -Math.cos(ang); // card axis (image space, y down)
    const dpx = -day, dpy = dax;
    const cx = p.at[0] * N, cy = (1 - p.at[1]) * N;
    const flip = p.flip ? -1 : 1, shade = p.shade ?? 1, wsc = p.width ?? 1;
    // bounding box of the placed sprite in card space
    const half = Math.max(sp.w, sp.h) / k * 1.5;
    const x0 = Math.max(0, Math.floor(cx - half)), x1 = Math.min(N - 1, Math.ceil(cx + half));
    const y0 = Math.max(0, Math.floor(cy - half)), y1 = Math.min(N - 1, Math.ceil(cy + half));
    for (let y = y0; y <= y1; y++) for (let x = x0; x <= x1; x++) {
      const rx = x - cx, ry = y - cy;
      const t = (rx * dax + ry * day) * k, u = (rx * dpx + ry * dpy) * k * flip / wsc;
      const sx = bx + t * ax + u * px, sy = by + t * ay + u * py;
      if (sx < 0 || sy < 0 || sx >= sp.w - 1 || sy >= sp.h - 1) continue;
      const c = sample(sp, sx, sy); if (c[3] <= 0.001) continue;
      const col = grade([c[0] / c[3], c[1] / c[3], c[2] / c[3]], recipe.grade ?? {}).map(v => v * shade);
      const i = (y * N + x) * 4, a = Math.min(1, c[3]);
      // "over" composite (later placements on top)
      for (let ch = 0; ch < 3; ch++) acc[i + ch] = col[ch] * a + acc[i + ch] * (1 - a);
      acc[i + 3] = a + acc[i + 3] * (1 - a);
    }
  }
  // un-premultiply + bleed colour into transparent texels so mips/filtering do not halo
  const out = Buffer.alloc(N * N * 4), rgb = new Float32Array(N * N * 3), have = new Uint8Array(N * N);
  let mr = 0, mg = 0, mb = 0, mc = 0;
  for (let i = 0; i < N * N; i++) {
    const a = acc[i * 4 + 3];
    if (a > 0.02) { for (let c = 0; c < 3; c++) rgb[i * 3 + c] = acc[i * 4 + c] / a; have[i] = 1; mr += rgb[i * 3]; mg += rgb[i * 3 + 1]; mb += rgb[i * 3 + 2]; mc++; }
  }
  for (let pass = 0; pass < 16; pass++) {
    const nh = have.slice();
    for (let y = 0; y < N; y++) for (let x = 0; x < N; x++) {
      const i = y * N + x; if (have[i]) continue;
      let r = 0, g = 0, b = 0, c = 0;
      for (const [dx, dy] of [[1, 0], [-1, 0], [0, 1], [0, -1]]) {
        const xx = x + dx, yy = y + dy; if (xx < 0 || yy < 0 || xx >= N || yy >= N) continue;
        const j = yy * N + xx; if (!have[j]) continue; r += rgb[j * 3]; g += rgb[j * 3 + 1]; b += rgb[j * 3 + 2]; c++;
      }
      if (c) { rgb[i * 3] = r / c; rgb[i * 3 + 1] = g / c; rgb[i * 3 + 2] = b / c; nh[i] = 1; }
    }
    have.set(nh);
  }
  for (let i = 0; i < N * N; i++) {
    const col = have[i] ? [rgb[i * 3], rgb[i * 3 + 1], rgb[i * 3 + 2]] : [mr / mc, mg / mc, mb / mc];
    for (let c = 0; c < 3; c++) out[i * 4 + c] = Math.round(Math.min(1, col[c]) * 255);
    out[i * 4 + 3] = Math.round(Math.min(1, acc[i * 4 + 3]) * 255);
  }
  await sharp(out, { raw: { width: N, height: N, channels: 4 } }).png({ compressionLevel: 9 }).toFile(outPng);
  let cover = 0; for (let i = 0; i < N * N; i++) if (out[i * 4 + 3] >= 128) cover++;
  return { size: N, coverage: cover / (N * N) };
}

/** Fraction of a placement's opaque sprite texels that would land outside the card. */
function clipFrac(s, p) {
  const sp = s.cut, bx = s.base[0] - s.rect[0], by = s.base[1] - s.rect[1], tx = s.tip[0] - s.rect[0], ty = s.tip[1] - s.rect[1];
  const sl = Math.hypot(tx - bx, ty - by), ax = (tx - bx) / sl, ay = (ty - by) / sl, px = -ay, py = ax;
  const k = sl / p.len; // source px per card unit
  const ang = (p.angle ?? 0) * Math.PI / 180, dax = Math.sin(ang), day = Math.cos(ang); // card space, y up
  const dpx = day, dpy = -dax, f = (p.flip ? -1 : 1) * (p.width ?? 1);
  let tot = 0, out = 0;
  for (let y = 0; y < sp.h; y += 4) for (let x = 0; x < sp.w; x += 4) {
    if (sp.rgba[(y * sp.w + x) * 4 + 3] < 0.5) continue;
    const t = (x - bx) * ax + (y - by) * ay, u = (x - bx) * px + (y - by) * py;
    const cx = p.at[0] + (t * dax + u * f * dpx) / k, cy = p.at[1] + (t * day + u * f * dpy) / k;
    tot++; if (cx < 0.005 || cx > 0.995 || cy < 0 || cy > 0.995) out++;
  }
  return tot ? out / tot : 0;
}

/** Seeded scatter helper for recipes: fan of placements around a stem. */
export function rng(seed) { let s = seed >>> 0 || 1; return () => ((s = (s * 1664525 + 1013904223) >>> 0) / 4294967296); }
