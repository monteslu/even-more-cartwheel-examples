// What the game's surfaces share, ported from mrdoob's Erosion (Codevember 2026 / 19, MIT; see CREDITS):
// materials.js's lamina field, hashes and where(), noise-gpu.js's simplex noise with its gradient, noise-volume.js's
// noise volume (here an atlas of its 64 slices, read between two of them), and bake.js's turned() (the light of the
// bake turned for each pixel's normal by its lobe, carried from the vertices). Each takes the TSL it is given.
import { FLOOD, LAMINA, SEAM, SETS, sunDirection } from '../../tools/erosion/vendor/canyon.js';

export { FLOOD, LAMINA, SEAM, SETS, sunDirection };
export const GRADS = 128;
export const PERIOD = 5.12, STRATA_TEXELS = 4096, VOLUME = { CELLS: 8, TEXELS: 64, TILE: 66, ATLAS: 528 };
export const ROCK = {
  orange: [.55, .39, .27], rust: [.45, .285, .195], pale: [.68, .55, .41], red: [.46, .185, .14], mud: [.62, .46, .31], sand: [.48, .355, .255],
  mean: [.54, .38, .262]
};
export const REC709 = [.2126, .7152, .0722];

// materials.js where(): worked out only where it shows, and 0 elsewhere.
export const whereOf = TSL => (shows, given, zero, make) => TSL.Fn(() => {
  const held = given.map(node => node.toVar()), result = zero.toVar();
  TSL.If(shows, () => { result.assign(make(...held)); });
  return result;
})().toVar();

// materials.js hashes (Hoskins)
export function hashes(TSL) {
  const { fract, sin, dot, vec2, vec3, vec4 } = TSL;
  const hash2 = c => fract(sin(vec2(dot(c, vec2(127.1, 311.7)), dot(c, vec2(269.5, 183.3)))).mul(43758.5453));
  const hash22 = c => {
    const q = fract(vec3(c.x, c.y, c.x).mul(vec3(.1031, .103, .0973))), r = q.add(dot(q, vec3(q.y, q.z, q.x).add(33.33)));
    return fract(vec2(r.x.add(r.y).mul(r.z), r.x.add(r.z).mul(r.y)));
  };
  const hash31 = c => { const q = fract(c.mul(.1031)), r = q.add(dot(q, vec3(q.z, q.y, q.x).add(31.32))); return fract(r.x.add(r.y).mul(r.z)); };
  const hash33 = c => { const q = fract(c.mul(vec3(.1031, .103, .0973))), r = q.add(dot(q, vec3(q.y, q.x, q.z).add(33.33))); return fract(vec3(r.x.add(r.y).mul(r.z), r.x.add(r.z).mul(r.y), r.y.add(r.z).mul(r.x))); };
  const hash42 = c => {
    const q = fract(vec4(c.x, c.y, c.x, c.y).mul(vec4(.1031, .103, .0973, .1099))), r = q.add(dot(q, q.wzxy.add(33.33)));
    return fract(r.xxyz.add(r.yzzw).mul(r.zywx));
  };
  return { hash2, hash22, hash31, hash33, hash42 };
}

// noise-gpu.js: simplex noise with its gradient (value in x, gradient in yzw), pcg3d hashed corners
export function noiseNode(TSL, seed = 1) {
  const { Fn, dot, float, floor, max, min, step, uint, vec3, vec4 } = TSL;
  const hashed = cell => {
    const v = cell.mul(uint(1664525)).add(uint(1013904223));
    const x = v.x.add(v.y.mul(v.z)).toVar(), y = v.y.add(v.z.mul(x)).toVar(), z = v.z.add(x.mul(y)).toVar();
    const a = x.bitXor(x.shiftRight(uint(16))).toVar(), b = y.bitXor(y.shiftRight(uint(16))).toVar(), c = z.bitXor(z.shiftRight(uint(16))).toVar();
    return a.add(b.mul(c));
  };
  const sign = (h, bit) => float(h.shiftRight(uint(bit)).bitAnd(uint(1))).mul(2).sub(1);
  const gradient = cell => {
    const h = hashed(cell).toVar(), axis = h.shiftRight(uint(8)).mod(uint(3)).toVar();
    return vec3(sign(h, 0).mul(axis.notEqual(uint(0)).select(float(1), float(0))), sign(h, 1).mul(axis.notEqual(uint(1)).select(float(1), float(0))), sign(h, 2).mul(axis.notEqual(uint(2)).select(float(1), float(0)))).toVar();
  };
  const corner = (x, g) => {
    const t = float(.6).sub(dot(x, x)).max(0).toVar(), t2 = t.mul(t).toVar(), gx = dot(g, x).toVar();
    return vec4(t2.mul(t2).mul(gx), g.mul(t2.mul(t2)).sub(x.mul(t.mul(t2).mul(gx).mul(8))));
  };
  return Fn(([position]) => {
    const s = position.x.add(position.y).add(position.z).mul(1 / 3), cell = floor(position.add(s)).toVar();
    const t = cell.x.add(cell.y).add(cell.z).mul(1 / 6), x0 = position.sub(cell).add(t).toVar();
    const g = step(x0.yzx, x0.xyz).toVar(), l = g.oneMinus().toVar(), i1 = min(g, l.zxy).toVar(), i2 = max(g, l.zxy).toVar();
    const x1 = x0.sub(i1).add(1 / 6).toVar(), x2 = x0.sub(i2).add(1 / 3).toVar(), x3 = x0.sub(.5).toVar();
    const at = offset => cell.add(offset).add(1048576 + seed * 4099).toUVec3();
    return corner(x0, gradient(at(vec3(0)))).add(corner(x1, gradient(at(i1)))).add(corner(x2, gradient(at(i2)))).add(corner(x3, gradient(at(vec3(1))))).mul(32);
  });
}

// three r187 MaterialXNoise.js mx_noise_float (mx_perlin_noise_float: Perlin noise over the integer lattice, its fade,
// its trilinear blend of the eight corners' gradients and its 0.982), with each lattice point's gradient read from a
// table (a volume of every point a surface reaches, texel by texel: src/world.c) in place of its hash: the same field
export function latticeNoise(TSL, table, at, size) {
  const { floor, vec3, dot, mix, texture3D } = TSL;
  return q => {
    const cell = floor(q).toVar(), f = q.sub(cell).toVar(), base = cell.sub(at.xyz).add(.5).toVar();
    const fade = f.mul(f).mul(f).mul(f.mul(f.mul(6).sub(15)).add(10)).toVar();
    const corner = (x, y, z) => dot(texture3D(table, base.add(vec3(x, y, z)).div(size.xyz)).rgb.mul(2).round().sub(1), f.sub(vec3(x, y, z)));
    const along = (y, z) => mix(corner(0, y, z), corner(1, y, z), fade.x);
    return mix(mix(along(0, 0), along(1, 0), fade.y), mix(along(0, 1), along(1, 1), fade.y), fade.z).mul(.982);
  };
}

// noise-volume.js: four fields at a point (in cells), from the volume itself (a 3D texture of TEXELS a side, repeating
// as noise-volume.js's 3D texture does, read with the hardware's filter in all three directions)
export function volume3Of(TSL, vol) {
  const { texture3D } = TSL;
  return p => texture3D(vol, p.div(VOLUME.CELLS));
}

// noise-gpu.js's simplex noise with its gradient (value in x, gradient in yzw), each corner's gradient one of the
// twelve noise-gpu.js picks from (two axes, each signed), read from a table of them (GRADS cells a side, repeating:
// src/world.c) in place of its hash; seed moves where in the table a noise reads
export function gradNoiseNode(TSL, table, seed = 1) {
  const { Fn, dot, float, floor, max, min, step, vec3, vec4, texture3D } = TSL;
  const from = vec3(seed * 41 + .5, seed * 67 + .5, seed * 89 + .5);
  const corner = (x, g) => {
    const t = float(.6).sub(dot(x, x)).max(0).toVar(), t2 = t.mul(t).toVar(), gx = dot(g, x).toVar();
    return vec4(t2.mul(t2).mul(gx), g.mul(t2.mul(t2)).sub(x.mul(t.mul(t2).mul(gx).mul(8))));
  };
  return Fn(([position]) => {
    const s = position.x.add(position.y).add(position.z).mul(1 / 3), cell = floor(position.add(s)).toVar();
    const t = cell.x.add(cell.y).add(cell.z).mul(1 / 6), x0 = position.sub(cell).add(t).toVar();
    const g = step(x0.yzx, x0.xyz).toVar(), l = g.oneMinus().toVar(), i1 = min(g, l.zxy).toVar(), i2 = max(g, l.zxy).toVar();
    const x1 = x0.sub(i1).add(1 / 6).toVar(), x2 = x0.sub(i2).add(1 / 3).toVar(), x3 = x0.sub(.5).toVar();
    const gradient = offset => texture3D(table, cell.add(offset).add(from).div(GRADS)).rgb.mul(2).round().sub(1);
    return corner(x0, gradient(vec3(0))).add(corner(x1, gradient(i1))).add(corner(x2, gradient(i2))).add(corner(x3, gradient(vec3(1)))).mul(32);
  });
}

// noise-volume.js: four fields at a point (in cells), from the atlas (its slices 8 by 8, each with a texel of
// border, so the linear filter wraps as the 3D texture's repeat does), between the two slices round the point
export function volumeOf(TSL, atlas) {
  const { texture, vec2, floor, fract, mix, float } = TSL;
  const { CELLS, TEXELS, TILE, ATLAS } = VOLUME;
  const slice = (z, xy) => {
    const ox = z.mod(8), oy = floor(z.div(8));
    return texture(atlas, vec2(ox, oy).mul(TILE).add(1).add(xy).div(ATLAS)).level(0);
  };
  return p => {
    const q = p.div(CELLS).mul(TEXELS).toVar(), xy = fract(q.xy.div(TEXELS)).mul(TEXELS), zf = q.z.sub(.5).toVar();
    const z0 = floor(zf).mod(TEXELS).toVar(), z1 = z0.add(1).mod(TEXELS), f = fract(zf);
    return mix(slice(z0, xy), slice(z1, xy), f);
  };
}

// materials.js laminaField(): the set a point lies in, its base and top, colour, lamina level and gradients; the
// sets' tables are a texture of 40 columns and three rows (bases, dips, kinds), read texel by texel
export function laminaField(TSL, p, sets) {
  const { sin, cos, vec2, vec3, floor, step, mix, exp, dot, texture, float } = TSL;
  const N = SETS.list.length;
  const ofSet = (row, i) => texture(sets, vec2(i.sub(SETS.from).clamp(0, N - 1).floor().add(.5).div(N), (row + .5) / 3)).level(0);
  let w = p.x.mul(LAMINA.tilt[0]).add(p.z.mul(LAMINA.tilt[1])), grad = vec3(LAMINA.tilt[0], 1, LAMINA.tilt[1]);
  for (const [kx, kz, phase, amplitude] of LAMINA.warp) {
    const a = p.x.mul(kx).add(p.z.mul(kz)).add(phase);
    w = w.add(sin(a).mul(amplitude));
    grad = grad.add(vec3(kx, 0, kz).mul(cos(a).mul(amplitude)));
  }
  const ell = p.y.add(w).toVar(), ripple = p.x.mul(2.1).sub(p.z.mul(1.7)).toVar();
  const base = i => { const b = ofSet(0, i).toVar(); return i.mul(LAMINA.bedHeight).add(b.x).add(sin(p.x.mul(b.y).add(p.z.mul(b.z)).add(b.w)).mul(SETS.swell)).add(sin(ripple.add(i.mul(3.1))).mul(SETS.ripple)); };
  const i = floor(ell.div(LAMINA.bedHeight)).toVar(), k = i.sub(step(ell, base(i))).add(step(base(i.add(1)), ell)).toVar();
  const above = ell.sub(base(k)).toVar(), under = base(k.add(1)).sub(ell).toVar();
  const own = ofSet(1, k).toVar(), across = vec3(own.x, 0, own.y);
  const kind = ofSet(2, k).toVar(), over = ofSet(2, k.add(1)).toVar(), beside = mix(ofSet(2, k.sub(1)), over, step(under, above)).toVar();
  const colour = mix(kind, beside, exp(above.min(under).mul(-1 / .09)).mul(.5)).toVar();
  return { ell, k, above, under, tone: colour.y, red: colour.x, seam: over.z, lamina: ell.add(dot(p, across)).add(own.z), dip: grad.add(across).toVar(), grad };
}

// bake.js turned(): the light gathered (`gathered`, carried from the vertex) turned for the normal `n` by the lobe
// (v times the level, and the level) carried with it; `gain` is the bake's strength
export function turnedLight(TSL, gathered, lobe, n, gain) {
  const { dot, pow, vec3, float } = TSL;
  const rec = vec3(...REC709);
  const reading = (v, nn) => {
    const reach = v.length().max(1e-4), q = dot(v, nn).div(reach).mul(.5).add(.5).max(1e-4), p = reach.mul(2).add(1), a = reach.oneMinus().div(reach.add(1));
    return a.add(a.oneMinus().mul(p.add(1)).mul(pow(q, p)));
  };
  const levelHere = lobe.w.max(1e-6);
  return gathered.mul(gain).mul(reading(lobe.xyz.div(levelHere), n).mul(levelHere).div(dot(gathered, rec).add(1e-3)).clamp(.25, 3));
}

// ball.js shade(): how much of its light a point keeps beside the ball (`ball`: its middle and radius; `on`)
export function ballShade(TSL, ball, on, p, n) {
  const { dot } = TSL;
  const d = ball.xyz.sub(p), l = d.length().max(1e-3), h = l.div(ball.w).max(1);
  return dot(n, d).div(l).mul(.55).add(.45).max(0).div(h.pow(1.6)).mul(on).oneMinus().clamp(.04, 1);
}

// the camera's place in the world, from the view matrix (a Lambert program has no cameraPosition): -R^T t
export function cameraAt(TSL) {
  const { cameraViewMatrix: V, vec3, dot } = TSL;
  const t = V.element(3).xyz;
  return vec3(dot(V.element(0).xyz, t), dot(V.element(1).xyz, t), dot(V.element(2).xyz, t)).negate();
}

// the ball's shadow in the sun (the sun's shadow map holds the canyon alone, drawn once a course; the ball's own is
// worked out here, exactly): how much of the sun reaches p past the ball (`ball`: its middle and radius; `on`), the
// edge softened by the sun's own width (about half a degree) over the distance to the ball, as a shadow map's filter
// softens it. Multiplies what the engine's sun gives (the surface's colour), never the bake's light.
export function ballSun(TSL, ball, on, p) {
  const { dot, normalize, smoothstep, step, vec3, float, mix } = TSL;
  const toSun = normalize(vec3(sunDirection.x, sunDirection.y, sunDirection.z));
  const c = ball.xyz.sub(p), along = dot(c, toSun), off = c.sub(toSun.mul(along)).length();
  const soft = along.max(0).mul(.0093).add(.035);
  const lit = smoothstep(ball.w.sub(soft), ball.w.add(soft), off);
  return mix(float(1), lit, step(0, along).mul(on));
}
