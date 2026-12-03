// narrowline: the ball's polished steel, ported from mrdoob's Erosion (Codevember 2026 / 19, MIT; see CREDITS), ball.js:
// its finish fixed to it, a little uneven (dents of two sizes, his mx_noise_float fields) and scratched (SCRATCHES:
// straight grooves of three sizes in cells round it, each laid in its surface, its sides leaning in), so it is seen
// to turn as it rolls. Where his ball draws its own mirror map, this one is the engine's metal reflecting a cube
// captured at its middle every frame: a scratch blurs and lightens what it reflects (his read at a coarser level,
// times 2.2) as more roughness and a lighter steel. In a beam the sun catches the scratches (his caught): each where
// it would send the sun the camera's way, as a fine groove sends what falls on it round a cone about itself; `sun` is
// the sun's irradiance times the share of the ball in it (src/fx.c), the engine's own sun gives the mirror's glint.
import { cameraAt, sunDirection } from './lib/erosion.mjs';

export const name = 'erosteel';
export const params = { wear: 'float', sun: 'vec4' };

const RADIUS = .43;
const SCRATCHES = [{ cells: 10, share: .45, long: .8, wide: .0014, seed: 3 }, { cells: 6, share: .5, long: .8, wide: .0018, seed: 1 }, { cells: 3, share: .6, long: .8, wide: .0024, seed: 2 }];

export function surface({ TSL, p: P, base, caster }) {
  if (caster) return {};
  const { float, vec3, vec4, abs, dot, floor, fwidth, hash, mix, mx_noise_float, normalize, reflect, smoothstep, step, cameraViewMatrix, modelWorldMatrix, positionGeometry, positionWorld } = TSL;
  const q = positionGeometry.div(RADIUS), qn = q.normalize();
  const scratched = (normal, { cells, share, long, wide, seed }) => {
    const x = q.mul(cells).add(seed * 17.31), cell = floor(x), f = x.sub(cell).sub(.5), b = cell.x.mul(157).add(cell.y.mul(311)).add(cell.z.mul(613)).add(10007 + seed * 7919);
    const h = i => hash(b.add(i * 131)), flat = v => v.sub(normal.mul(dot(v, normal)));
    const way = flat(vec3(h(1), h(2), h(3)).mul(2).sub(1)).normalize().toVar(), from = vec3(h(4), h(5), h(6)).sub(.5).mul(.16), half = h(7).mul(long * .25).add(long * .25);
    const off = flat(f.sub(from)), along = dot(off, way), across = off.sub(way.mul(along.clamp(half.negate(), half))).length().div(cells).mul(RADIUS);
    const pixel = fwidth(positionWorld).length().mul(.7), width = pixel.max(wide);
    const amount = smoothstep(width, 0, across).mul(float(wide).div(width)).mul(smoothstep(half, half.mul(.55), abs(along))).mul(step(h(0), float(share))).mul(h(8).mul(.7).add(.3));
    const inward = off.sub(way.mul(along.clamp(half.negate(), half))).negate().normalize();
    return { amount, way: modelWorldMatrix.mul(vec4(way, 0)).xyz.normalize(), lean: modelWorldMatrix.mul(vec4(inward, 0)).xyz.normalize().mul(amount.mul(.3)) };
  };
  const n0 = modelWorldMatrix.mul(vec4(qn, 0)).xyz.normalize();
  const dents = vec3(mx_noise_float(q.mul(6)), mx_noise_float(q.mul(6).add(19)), mx_noise_float(q.mul(6).add(41))).mul(.026)
    .add(vec3(mx_noise_float(q.mul(17).add(5)), mx_noise_float(q.mul(17).add(23)), mx_noise_float(q.mul(17).add(47))).mul(.009));
  const scratches = SCRATCHES.map(size => scratched(qn, size));
  const n = n0.add(modelWorldMatrix.mul(vec4(dents, 0)).xyz.mul(P.wear)).add(scratches.reduce((sum, s) => sum.add(s.lean), vec3(0)).mul(P.wear)).normalize();
  const marked = scratches.reduce((most, s) => most.max(s.amount), float(0)).mul(P.wear);
  const toSun = normalize(vec3(sunDirection.x, sunDirection.y, sunDirection.z));
  const r = reflect(positionWorld.sub(cameraAt(TSL)).normalize(), n), lit = step(0, dot(n, toSun));
  const caught = scratches.reduce((sum, s) => sum.add(s.amount.mul(smoothstep(.06, 0, abs(dot(r, s.way).sub(dot(toSun, s.way)))))), float(0)).mul(lit).mul(4).mul(P.wear);
  const steel = mix(vec3(.6, .59, .57), vec3(.95), dot(r.negate(), n).abs().oneMinus().pow(5));
  return {
    emissive: base.emissive.add(P.sun.xyz.mul(caught).mul(steel)),
    normal: cameraViewMatrix.mul(vec4(n, 0)).xyz.normalize(),
    roughness: base.roughness.add(marked.mul(.3)),
    color: vec4(mix(base.color.rgb, vec3(.95), marked.mul(.5)), 1),
  };
}
