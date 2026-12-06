// erosion: a stone falling from high in the slot (src/course.c): a block of the canyon's upper sandstone, paler than
// the wall it falls past, its laminae crossing it in a set of their own (fine beds, a darker parting now and then),
// its grain and a little iron, all fixed to the stone as it tumbles. Lit by the engine's sun where it reaches and
// (`light`: the bake's light of the walls at the height the stone has reached, src/course.c) as its emissive, the top
// towards the crack overhead, the underside in its own shade.
export const name = 'erofall';
export const params = { light: 'vec4' };  // rgb: the bake's light where the stone is (times the scene's lux over pi)

const SIZE = .34, PALE = [.8, .66, .5], IRON = [1.06, .93, .82];

export function surface({ TSL, p: P, base, caster }) {
  if (caster) return {};
  const { float, vec3, vec4, abs, fract, mix, mx_noise_float, smoothstep, fwidth, modelWorldMatrix, normalLocal, positionGeometry, positionWorld } = TSL;
  const q = positionGeometry.div(SIZE);
  const wobble = mx_noise_float(q.mul(1.9).add(4.1)).toVar();
  const footprint = fwidth(positionWorld).length().max(1e-5), fine = smoothstep(.0015, .006, footprint).oneMinus();
  // (the beds: their level across the block, tilted and bent; a lamina every 1/22 of the block's size, a parting
  // every 1/5, each a thin dark line softened to the pixel)
  const level = q.y.add(q.x.mul(.28)).add(q.z.mul(.12)).add(wobble.mul(.035));
  const line = (every, width) => smoothstep(width, 0, abs(fract(level.mul(every)).sub(.5)).sub(.5).abs());
  const lamina = line(22, .14), parting = line(5, .05);
  const grain = mx_noise_float(q.mul(70)).mul(.6).add(mx_noise_float(q.mul(150).add(3.7)).mul(.4)).mul(fine);
  const iron = smoothstep(-.15, .5, mx_noise_float(q.mul(1.3).add(9.2)));
  const tone = float(1).sub(lamina.mul(.1)).sub(parting.mul(.22)).add(grain.mul(.1)).add(wobble.mul(.05));
  const albedo = vec3(...PALE).mul(mix(vec3(1), vec3(...IRON), iron)).mul(tone).toVar();
  const n = modelWorldMatrix.mul(vec4(normalLocal, 0)).xyz.normalize();
  const up = n.y.mul(.5).add(.5), lit = up.mul(up).mul(1.05).add(.16);
  return { color: vec4(albedo, 1).mul(base.color), emissive: base.emissive.add(albedo.mul(P.light.xyz).mul(lit)) };
}
