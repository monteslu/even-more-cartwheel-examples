// erosion: the canyon's sandstone, ported line for line from mrdoob's Erosion (Codevember 2026 / 19, MIT; see
// CREDITS), materials.js createSandstone(): the beds and laminae of the lamina field, the stratigraphic column and the
// ribs read at the level of the rock over what a pixel spans, the noise volume's broad patches, the grain, the pits,
// the knots, the mud runs and the dark skin, the seams and partings and notches; the relief from all of them along
// the field's gradient; lit by the bake's light turned for the relief (his lightMapNode, which three's Lambert adds
// as irradiance times the albedo over pi: here the emissive) beside the engine's sun and its shadow.
// The light comes with each vertex: the light gathered in its colour (the material keeps vertex colours on, so the
// colour returned is the albedo over it), the lobe it is turned by in its two uv sets (src/view.c packs them).
import { whereOf, hashes, gradNoiseNode, volume3Of, latticeNoise, laminaField, turnedLight, ballShade, ballSun, cameraAt, ROCK, FLOOD, SEAM, PERIOD, STRATA_TEXELS } from './lib/erosion.mjs';

export const name = 'erorock';
export const params = {
  strata: { texture: true, wrap: 'repeat', filter: 'linear', mipmaps: true },
  ribtex: { texture: true, wrap: 'repeat', filter: 'linear', mipmaps: true },
  volume: { texture3d: true, wrap: 'repeat', filter: 'linear' },  // the noise volume (src/world.c: from the asset's atlas)
  sets: { texture: true, wrap: 'clamp', filter: 'nearest' },
  look: 'vec4',   // bands, relief, laminae, ribs (settings.js)
  light: 'vec4',  // turn, the bake's strength, the ball shown (1) or not, 0
  ball: 'vec4',   // the ball's middle and radius
  grads: { texture3d: true, wrap: 'repeat', filter: 'nearest' },  // the grain noise's gradients (src/world.c)
  runs: { texture3d: true, wrap: 'clamp', filter: 'nearest' },  // the mud runs' lattice (src/world.c)
  runsAt: 'vec4',   // its first lattice point
  runsSize: 'vec4', // its points along x, y and z
  lod: 'vec4',    // x: how many times coarser than the pixel the rock is worked out (1; the ball's reflection, which shows it
                  // minified many times over, a few times coarser: src/world.c)
};

export function surface({ TSL, p: P, base, caster }) {
  if (caster) return {};
  const {
    float, vec2, vec3, vec4, abs, cos, dFdx, dFdy, dot, exp, floor, fract, fwidth, log2, mix, mx_noise_float, smoothstep, step, texture,
    cameraViewMatrix, normalWorldGeometry, positionWorld, uv, vertexColor,
  } = TSL;
  const where = whereOf(TSL), { hash31, hash33 } = hashes(TSL), grainNoise = gradNoiseNode(TSL, P.grads, 7), volume = volume3Of(TSL, P.volume);
  const look = { bands: P.look.x, relief: P.look.y, laminae: P.look.z, ribs: P.look.w };
  const atLevel = (ell, pixel, from) => texture(from, vec2(ell.div(PERIOD), .5)).level(log2(pixel.mul(STRATA_TEXELS / PERIOD * .55).max(.35)));

  const p = positionWorld, cameraPosition = cameraAt(TSL);
  const { ell, above, under, tone: setTone, red, seam, lamina, dip, grad } = laminaField(TSL, p, P.sets);
  const coarse0 = P.lod.x, seen = P.lod.x.lessThan(1.5); // (seen: drawn for the view; the reflection leaves out what only the view shows)
  const spread = fwidth(ell).mul(coarse0).max(1e-5), pixel = abs(dot(dFdx(p), dip)).add(abs(dot(dFdy(p), dip))).mul(coarse0).max(1e-5).toVar(), footprint = fwidth(p).length().mul(coarse0).max(1e-5).toVar();
  const broad = volume(p.mul(.8)).toVar(), mid = volume(p.mul(1.45).add(3.3)).toVar(), wide = volume(p.mul(vec3(.21, .29, .21)).add(5.7)).toVar();
  const level = lamina.add(broad.x.mul(.03)).add(volume(p.mul(2.6).add(7.9)).x.mul(.0025)).toVar();
  const along = mid.x, comes = mix(smoothstep(-.75, .15, along), float(.8), smoothstep(.012, .05, pixel));
  const fine = atLevel(level, pixel, P.strata).toVar();
  const coarse = atLevel(level.div(9).add(1.7), pixel.div(9), P.strata).toVar();
  const lens = smoothstep(-.35, .35, broad.y);
  const ragged = volume(p.mul(6.3).add(1.9)).toVar(), rib = atLevel(level.add(ragged.z.mul(.0035)), pixel, P.ribtex).toVar();
  const swell = atLevel(level.div(5).add(2.3), pixel.div(5), P.ribtex).toVar();
  const edgeOn = smoothstep(.1, .6, abs(dot(normalWorldGeometry, cameraPosition.sub(p).normalize()))).mul(.85).add(.15);
  const stretch = smoothstep(-.25, .4, wide.x.add(broad.z.mul(.35)));
  const weathered = p.y.add(wide.z.mul(1.6)).add(broad.w.mul(.5)).sub(FLOOD.least).div(FLOOD.range).clamp(0, 1).sqrt().toVar();
  const ribbing = smoothstep(-.4, .45, mid.z.add(broad.w.mul(.6)).add(wide.y.mul(.5))).mul(.85).add(.15).mul(edgeOn.mul(.5).add(.5)).mul(weathered.mul(.5).add(.9)).mul(ragged.y.mul(.9).add(ragged.x.mul(.5)).add(1).clamp(.35, 1.6)).mul(look.ribs).toVar();
  const swelling = lens.mul(.7).add(.3).mul(edgeOn.mul(.6).add(.4)).mul(weathered.mul(.4).add(.8)).mul(look.ribs);
  const showing = comes.mul(edgeOn).mul(stretch.mul(.8).add(.2)).mul(look.laminae).mul(weathered.mul(.5).add(.95));

  const iron = red.add(smoothstep(.05, .5, wide.z.add(mid.w.mul(.3))).mul(.2)).add(smoothstep(.1, .5, coarse.g).mul(lens).mul(.28)).clamp(0, .8).mul(look.bands);
  const bed = mix(mix(mix(vec3(...ROCK.orange), vec3(...ROCK.rust), setTone.mul(.32).mul(look.bands)), vec3(...ROCK.pale), smoothstep(.7, 1, setTone).mul(.36).mul(look.bands)), vec3(...ROCK.red), iron);
  const sandpaper = where(footprint.lessThan(.014).and(seen), [p], vec4(0), q => grainNoise(q.mul(110)));
  const grain = sandpaper.x.mul(.07).mul(smoothstep(.003, .012, footprint).oneMinus());
  const blotch = mid.y, mottle = blotch.mul(.035);
  const tone = bed.mul(coarse.g.mul(.12).mul(lens.mul(.7).add(.3)).mul(look.bands).add(fine.g.mul(.1).mul(showing)).add(mottle).add(grain).add(1));
  const pits = (size, share, least, most, seed) => {
    const found = where(footprint.lessThan(most * .5).and(seen), [p, normalWorldGeometry, footprint], vec4(0), (q, n, fp) => {
      const cell = floor(q.div(size).add(seed)), h = hash31(cell), at = hash33(cell.add(19.7)).mul(.6).add(.2).add(cell.sub(seed)).mul(size);
      const off = q.sub(at), flat = off.sub(n.mul(dot(off, n)));
      const radius = h.mul(most - least).add(least), reach = flat.length().div(radius);
      const pit = step(1 - share, fract(h.mul(7.31))).mul(smoothstep(.45, 1, reach).oneMinus()).mul(smoothstep(.2, .5, fp.div(radius)).oneMinus());
      return vec4(flat.div(radius).mul(pit), pit);
    });
    return { pit: found.w, slope: found.xyz };
  };
  const small = pits(.06, .2, .002, .0055, 0), large = pits(.31, .3, .005, .013, 7);
  const knotty = smoothstep(-.06, .26, wide.w.add(weathered.mul(.22)).add(mid.z.mul(.25)).sub(.05)).toVar();
  const knots = (size, share, least, most, seed) => {
    const found = where(knotty.greaterThan(.01).and(footprint.lessThan(most * 1.3)).and(seen), [p, normalWorldGeometry, footprint, knotty], vec4(0), (q, n, fp, kn) => {
      const cell = floor(q.div(size).add(seed)), h = hash31(cell), at = hash33(cell.add(43.1)).mul(.5).add(.25).add(cell.sub(seed)).mul(size);
      const off = q.sub(at), flat = off.sub(n.mul(dot(off, n)));
      const radius = h.mul(most - least).add(least), reach = flat.length().div(radius);
      const knot = step(float(1).sub(kn.mul(share)), fract(h.mul(9.17))).mul(smoothstep(.35, 1, reach).oneMinus()).mul(smoothstep(.5, 1.5, fp.div(radius)).oneMinus());
      return vec4(flat.div(radius).mul(knot), knot);
    });
    return { knot: found.w, slope: found.xyz };
  };
  const knotA = knots(.025, 1, .003, .0072, 3), knotB = knots(.043, .8, .006, .0125, 11);
  const proud = knotA.slope.add(knotB.slope).mul(-2.1), proudTone = knotA.knot.max(knotB.knot);
  const muddy = smoothstep(.05, .5, wide.y).toVar();
  const skin = smoothstep(.45, .85, weathered).mul(smoothstep(.1, .5, wide.x.negate().add(broad.x.mul(.3)))).toVar();
  const runNoise = latticeNoise(TSL, P.runs, P.runsAt, P.runsSize);
  const runs = where(muddy.max(skin).greaterThan(0), [p], float(0), q => runNoise(q.mul(vec3(4, .11, 4)).add(11)));
  const seamed = seam.mul(smoothstep(.12, .2, under)).mul(smoothstep(SEAM.height + .1, SEAM.height - .08, under)).toVar();
  const wander = broad.x.mul(.04).add(mid.x.mul(.03)).add(ragged.x.mul(.028)), gapes = smoothstep(.02, .4, mid.w.add(broad.y.mul(.4)).add(ragged.y.mul(.6))).mul(.0105).add(.0005).toVar();
  const off = under.sub(SEAM.crack).add(wander).div(gapes.max(spread.mul(1.2))), crack = exp(off.mul(off).negate()).mul(gapes.div(gapes.max(spread.mul(1.2)))).mul(seamed);
  const gap = smoothstep(-.4, .4, mid.z.add(broad.x.mul(.5))).mul(.005).add(.0025).max(spread.mul(.8)).toVar(), apart = above.min(under).div(gap), parting = exp(apart.mul(apart).negate()).mul(smoothstep(-.3, .35, broad.z.add(mid.x.mul(.5))).mul(.85).add(.15)).mul(float(.006).div(gap).min(1)).toVar();
  const cut = smoothstep(-.2, .4, wide.y.add(broad.w.mul(.5)).add(red.mul(.2))).mul(edgeOn.mul(.5).add(.5)), notch = exp(under.mul(-1 / .075)).mul(cut).toVar(), lip = exp(above.mul(-1 / .02)).mul(cut);
  const run = smoothstep(.15, .6, runs).mul(muddy), stain = smoothstep(-.1, .6, runs.negate()).mul(skin);
  const up = normalWorldGeometry.y, dusted = smoothstep(.46, .78, up.add(blotch.mul(.16)).add(sandpaper.x.mul(.05).mul(smoothstep(.003, .012, footprint).oneMinus())));
  const lined = mix(tone, vec3(...ROCK.pale).mul(1.3), fine.b.mul(1.5).min(1).mul(showing).mul(.4));
  const grooved = lined.mul(fine.a.sub(.3).clamp(-1, .6).mul(.13).mul(showing).add(1)).mul(small.pit.mul(.3).add(large.pit.mul(.4)).oneMinus());
  const muddied = mix(grooved.mul(rib.g.mul(ribbing).mul(.46).add(swell.g.mul(swelling).mul(.42)).oneMinus()), vec3(...ROCK.mud).mul(grain.mul(2).add(1)), run.mul(.38)).mul(mix(vec3(1), vec3(.58, .52, .5), stain.mul(.6))).mul(proudTone.mul(.1).add(1)).mul(crack.mul(.36).add(parting.mul(.34)).add(notch.mul(.26)).oneMinus());
  const albedo = mix(muddied, vec3(...ROCK.sand).mul(.92).mul(grain.add(1)), dusted.mul(.8)).toVar();

  const clean = dusted.oneMinus();
  const slope = fine.r.mul(1.2).mul(showing).add(rib.r.mul(ribbing)).add(swell.r.mul(swelling)).add(coarse.r.mul(weathered.mul(.4).add(.4)).mul(lens).mul(stretch.mul(.5).add(.5)).mul(edgeOn.mul(.6).add(.4)).mul(look.bands)).mul(clean).mul(look.relief);
  const n = normalWorldGeometry;
  const roughness = sandpaper.yzw.mul(weathered.mul(.012).add(knotty.mul(.02)).add(seamed.mul(.03)).add(.015)).mul(smoothstep(.004, .014, footprint).oneMinus());
  const uneven = where(footprint.lessThan(.07).and(seen), [vec3(p.x.mul(4), lamina.mul(15), p.z.mul(4))], vec4(0), q => grainNoise(q)).yzw.mul(vec3(.004, .0055, .004)).mul(weathered.mul(.8).add(seamed.mul(2.5)).add(.9)).mul(smoothstep(.02, .07, footprint).oneMinus());
  const g = dip.mul(slope).add(grad.mul(off.mul(crack).mul(.65).add(parting.mul(.36)).sub(notch.mul(.42)).add(lip.mul(.34)))).add(uneven).add(small.slope.mul(1.2)).add(large.slope.mul(1.1)).add(proud).add(roughness).mul(look.relief);
  const bumped = n.sub(g.sub(n.mul(dot(g, n)))).normalize().toVar();

  // the bake's light, turned by the whole relief, and the ball's shade (main.js lightUp)
  const gathered = vertexColor().rgb.sub(1e-3).max(0), lobe = vec4(uv(0), uv(1));
  const light = turnedLight(TSL, gathered, lobe, bumped, P.light.y).mul(ballShade(TSL, P.ball, P.light.z, p, bumped));
  return {
    color: vec4(albedo.div(vertexColor().rgb.max(1e-6)).mul(ballSun(TSL, P.ball, P.light.z, p)), 1).mul(base.color),
    normal: cameraViewMatrix.mul(vec4(bumped, 0)).xyz.normalize(),
    emissive: base.emissive.add(albedo.mul(light).mul(1 / Math.PI)),
  };
}
