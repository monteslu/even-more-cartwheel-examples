// erosion: the canyon's sand, ported line for line from mrdoob's Erosion (Codevember 2026 / 19, MIT; see CREDITS),
// materials.js createSand(): trodden into overlapping prints and hummocks, rippled by the wind in patches, its grains
// as a pixel's footprint mixes them (and their shapes closer to), and its glints; the groove the ball leaves (ball.js
// track(), here read from a texture laid on the ground round the ball: src/fx.c writes it as the ball rolls). Lit
// by the bake's light turned for its relief, times the relief's own shading of that light (his userData.relief), the
// glints by the bake's light (his emissiveNode), beside the engine's sun and its shadow.
import { whereOf, hashes, turnedLight, ballShade, ballSun, cameraAt, ROCK, sunDirection } from './lib/erosion.mjs';

export const name = 'erosand';
export const params = {
  trail: { texture: true, wrap: 'repeat', filter: 'linear' },  // the groove: r how near the ball passed (m), g how far it had rolled
  trailAt: 'vec4',  // the trail texture's metres a texel, its size in texels, the ball's odometer (m), the half width of
                    // the window round the ball it holds (m; src/fx.c: wrapped, so read only inside it)
  light: 'vec4',    // turn, the bake's strength, the ball shown (1) or not, 0
  ball: 'vec4',
  noise: { texture: true, wrap: 'clamp', filter: 'linear' },  // the broad noise, worked out once a course (src/sandnoise.c)
  hump: { texture: true, wrap: 'clamp', filter: 'linear' },  // the hummocks' gradient over x and z (src/sandnoise.c), on the noise's grid
  noiseAt: 'vec4',  // where it lies: its corner (x, z), then its texels a metre over its width and height
  lod: 'vec4',      // x: how many times coarser than the pixel the sand is worked out (1; the ball's reflection a few times: src/world.c)
  clumps: { texture: true, wrap: 'repeat', filter: 'linear' },  // the clumps' noise, CLUMP.cells cells across (src/sandnoise.c)
  dice: { texture: true, wrap: 'repeat', filter: 'nearest' },  // DICE x DICE texels of random bytes (src/world.c): a grain's own dice
};
const DICE = 1024, CLUMP = { cells: 256, texels: 4 };

const TAU = Math.PI * 2;
const PRINT_CELL = .42, GRAIN = .0003;
const GRAINS = { white: [1.25, 1.55, 1.75], whiteShare: .14, dark: [.32, .3, .3], darkShare: .06, spread: .6, clumps: [.003, .009] };
const GRAIN_MEAN = GRAINS.white.map((w, i) => GRAINS.whiteShare * w + GRAINS.darkShare * GRAINS.dark[i] + (1 - GRAINS.whiteShare - GRAINS.darkShare));
const GLITTER = { smallest: .00045, perPixel: 1.37, sharpness: 250, gain: .09 };
const SKYWARD = (() => { const h = Math.hypot(sunDirection.x, sunDirection.z); return [sunDirection.x / h * .6, 1, sunDirection.z / h * .6]; })();
const GROOVE = { half: .145, deep: .028, fade: [9, 24] };

export function surface({ TSL, p: P, base, caster }) {
  if (caster) return {};
  const {
    float, vec2, vec3, vec4, abs, atan, cos, sin, cross, dFdx, dFdy, dot, exp, exp2, floor, fract, fwidth, log2, mix, mx_noise_float, mx_noise_vec3,
    normalize, inverseSqrt, smoothstep, step, texture, cameraViewMatrix, normalWorldGeometry, positionWorld, uv, vertexColor,
  } = TSL;
  const where = whereOf(TSL), { hash2, hash22 } = hashes(TSL);
  const prints = (xz, angle, offset) => {
    const ca = Math.cos(angle), sa = Math.sin(angle);
    const gg = vec2(xz.x.mul(ca).sub(xz.y.mul(sa)), xz.x.mul(sa).add(xz.y.mul(ca))).div(PRINT_CELL).add(offset);
    const cell = floor(gg), f = fract(gg);
    const h = hash2(cell), k = hash2(cell.add(17.31));
    const heading = atan(xz.y, xz.x).add(Math.PI / 2).add(k.x.sub(.5).mul(1.75)).sub(angle);
    const local = f.sub(h.sub(.5).mul(.18).add(.5)).mul(PRINT_CELL);
    const c = cos(heading), s = sin(heading);
    const al = local.x.mul(c).add(local.y.mul(s)), ac = local.y.mul(c).sub(local.x.mul(s));
    const size = k.y.mul(.2).add(.9);
    const arch = al.div(.035), waist = exp(arch.mul(arch).negate()).mul(.25).oneMinus();
    const r = vec2(al.div(size.mul(.12)), ac.div(size.mul(.048).mul(waist))).length();
    const depth = h.x.mul(h.x).mul(.007).add(.0025).mul(step(.12, h.y));
    const dish = smoothstep(0, 1, r).oneMinus(), rim = smoothstep(.8, 1.05, r).mul(smoothstep(1.05, 1.3, r).oneMinus());
    return depth.mul(rim.mul(.2).sub(dish));
  };
  const trodden = xz => prints(xz, 0, vec2(0, 0)).add(prints(xz, .64, vec2(.43, .71))).add(prints(xz, -1.1, vec2(.19, .37)).mul(.6));

  const p = positionWorld, xz = vec2(p.x, p.z).toVar(), cameraPosition = cameraAt(TSL);
  // the four broad fields (mx_noise_float of the position: the warp, the patches, the tint and the trodden), from the
  // texture src/sandnoise.c works them out into once a course
  const onGrid = xz.sub(P.noiseAt.xy).mul(P.noiseAt.zw).toVar();
  const broad = texture(P.noise, onGrid).level(0).toVar();
  // the hummocks (his two Perlin fields of xz, .03 and .008 high) as their gradient over xz, worked out once a course
  const hummockSlope = texture(P.hump, onGrid).level(0).xy;
  const pixel = fwidth(p).length().mul(P.lod.x).max(1e-5).toVar();
  const seen = P.lod.x.lessThan(1.5); // (drawn for the view; the reflection leaves out what only the view shows)
  const raised = where(pixel.lessThan(.06).and(seen), [p], float(0), q => trodden(vec2(q.x, q.z)).mul(smoothstep(-.05, .5, broad.w).mul(.75).add(.12)));
  // the groove (ball.js track()): the trail texture laid on the ground, a texel every trailAt.x metres
  const at = texture(P.trail, xz.div(P.trailAt.x).div(P.trailAt.y)).level(0), behind = P.trailAt.z.sub(at.g);
  const there = smoothstep(0, .12, behind).mul(smoothstep(GROOVE.fade[0], GROOVE.fade[1], behind).oneMinus()).mul(P.light.z).mul(step(at.r, .3))
    .mul(step(abs(xz.x.sub(P.ball.x)).max(abs(xz.y.sub(P.ball.z))), P.trailAt.w));
  const groove = where(there.greaterThan(0), [p, at, there], vec2(0), (q, passed, th) => {
    const ragged = mx_noise_float(q.mul(9)), x = abs(passed.r.add(ragged.mul(.012))).div(GROOVE.half);
    const inside = x.mul(x).oneMinus().max(0), berm = x.sub(1.22).div(.2);
    return vec2(exp(berm.mul(berm).negate()).mul(ragged.mul(.5).add(.75)).mul(.34).sub(inside).mul(GROOVE.deep).mul(th), smoothstep(0, .35, inside).mul(th));
  });
  const grooveHeight = groove.x, grooveInside = groove.y;
  const footprints = raised.mul(grooveInside.oneMinus()).add(grooveHeight), humps = seen.select(hummockSlope, vec2(0));
  // (the height's change over the pixel's step: the footprints' by the screen derivative, the hummocks' by their gradient)
  const dpdx = dFdx(p), dpdy = dFdy(p), dhdx = dFdx(footprints).add(dot(humps, dpdx.xz)), dhdy = dFdy(footprints).add(dot(humps, dpdy.xz));
  const r1 = cross(dpdy, normalWorldGeometry), r2 = cross(normalWorldGeometry, dpdx), det = dot(dpdx, r1);
  const slope = r1.mul(dhdx).add(r2.mul(dhdy)).div(det.abs().max(1e-12).mul(det.lessThan(0).select(float(-1), float(1)))).mul(smoothstep(.02, .06, pixel).oneMinus());
  const warp = broad.x.mul(1.6);
  const ripple = p.x.mul(.8).add(p.z.mul(.6)).add(warp).mul(TAU / .09);
  const patches = smoothstep(.22, .6, broad.y);
  const rippleSlope = cos(ripple).mul(smoothstep(.35, 1.2, fwidth(ripple)).oneMinus()).mul(patches).mul(.14).mul(grooveInside.oneMinus());
  const ex = dFdx(xz), ey = dFdy(xz), area = ex.x.mul(ey.y).sub(ex.y.mul(ey.x)).toVar(), footprint = area.abs().mul(P.lod.x.mul(P.lod.x)).max(1e-12);
  const side = footprint.sqrt().toVar();
  const grainColour = h => {
    const coated = vec3(1).add(vec3(1, .9, .75).mul(h.y.sub(.5).mul(GRAINS.spread)));
    return h.x.lessThan(GRAINS.darkShare).select(vec3(...GRAINS.dark), h.x.lessThan(GRAINS.darkShare + GRAINS.whiteShare).select(vec3(...GRAINS.white), coated)).div(vec3(...GRAIN_MEAN));
  };
  const grainLod = log2(side.div(GRAIN)).max(0), grainLevel = floor(grainLod);
  const mixed = l => {
    const cell = floor(xz.div(exp2(l).mul(GRAIN)));
    return grainColour(hash22(cell.add(vec2(l.mul(31.7), l.mul(11.3))))).sub(1).mul(exp2(l.negate())).add(1);
  };
  // (his mx_noise_vec3 of the position at each clump size, read from the texture of that noise over the sand's plane as
  // his was worked out, at the pixel's middle; each size from its own place in it)
  const clumping = GRAINS.clumps.map((size, i) => where(side.lessThan(size * 1.5).and(seen), [xz], vec3(0), w =>
    texture(P.clumps, w.div(size * CLUMP.cells).add(vec2(i * .371, i * .613))).level(0).rgb.mul(2).sub(1))
    .mul(smoothstep(.5, 1.5, side.div(size)).oneMinus())).reduce((a, b) => a.add(b)).toVar();
  const clumps = clumping.y.mul(.16), packing = vec3(clumping.x, 0, clumping.z).mul(.12);
  const tint = mix(mixed(grainLevel), mixed(grainLevel.add(1)), fract(grainLod)).add(clumps).toVar();
  const close = smoothstep(.7, 1.5, side.div(GRAIN)).oneMinus().toVar();
  const local = fract(xz.div(GRAIN)), centre = hash22(floor(xz.div(GRAIN)).add(5.1)).sub(.5).mul(.16).add(.5);
  const offset = local.sub(centre).div(.42), r = offset.length();
  const inside = smoothstep(.82, 1, r).oneMinus();
  const shape = mix(float(.55), r.mul(r).mul(.25).oneMinus(), inside).div(.73);
  const grainTilt = vec3(offset.x, 0, offset.y).mul(.7).mul(inside).mul(close);
  const n = normalWorldGeometry;
  const g = slope.add(vec3(.8, 0, .6).mul(rippleSlope)).add(grainTilt).add(packing);
  const bumped = n.sub(g.sub(n.mul(dot(g, n)))).normalize().toVar();
  const albedo = vec3(...ROCK.sand).mul(grooveInside.mul(.1).oneMinus()).mul(broad.z.mul(.08).add(1)).mul(tint).mul(mix(float(1), shape, close)).toVar();
  const skyward = normalize(vec3(...SKYWARD));
  const facing = dot(bumped, skyward).div(dot(n, skyward).max(.2)).clamp(.7, 1.35);
  const hollow = footprints.mul(10).add(1).clamp(.8, 1.03);
  const relief = mix(float(1), facing.mul(hollow), smoothstep(.02, .06, pixel).oneMinus());
  // the glitter
  const lod = log2(side.div(GLITTER.perPixel).max(GLITTER.smallest)), lvl = floor(lod), between = fract(lod);
  const reach = vec2(ex.x.abs().add(ey.x.abs()), ex.y.abs().add(ey.y.abs())).mul(.5), corner = xz.sub(reach).toVar();
  const halfArea = area.abs().mul(.5).toVar();
  const towardsCrack = normalize(cameraPosition.sub(p).normalize().add(vec3(0, 1, 0))).toVar();
  // (a grain's facet is the bump tilted by its dice, b + o with o = (dx, 0, dz): its glint is the cosine of it to the
  // crack's half vector, (b.t + o.t) / |b + o|, and |b + o|^2 = 1 + 2 o.b + o.o, b being of unit length)
  const bt = dot(bumped, towardsCrack).toVar(), bxz = vec2(bumped.x, bumped.z).toVar(), txz = vec2(towardsCrack.x, towardsCrack.z).toVar();
  const glitter = (o, count) => {
    // (each level its own dice: the table read from another place a level)
    const l = lvl.add(o), size = exp2(l), base = floor(corner.div(size)).toVar(), salt = vec2(l.mul(173), l.mul(79)).add(.5);
    // (a grain whose glint point lies outside the pixel's footprint adds nothing, and the footprint lies within
    // xz +- reach: only the cells up to the one holding xz + reach are worked out, the same sum for less)
    const span = floor(xz.add(reach).div(size)).sub(base).toVar();
    let sum = float(0);
    for (let j = 0; j < count; j++) for (let i = 0; i < count; i++) {
      sum = sum.add(where(span.x.greaterThanEqual(i).and(span.y.greaterThanEqual(j)), [], float(0), () => {
        const cell = base.add(vec2(i, j)), h = texture(P.dice, cell.add(salt).div(DICE)).level(0).mul(255 / 256).add(.5 / 256);
        const d = cell.add(h.xy).mul(size).sub(xz);
        const u = ey.y.mul(d.x).sub(ey.x.mul(d.y)), v = ex.x.mul(d.y).sub(ex.y.mul(d.x));
        const tilt = h.zw.sub(.5).mul(1.4), cosine = bt.add(dot(tilt, txz)).mul(inverseSqrt(dot(tilt, bxz.mul(2).add(tilt)).add(1)));
        return step(u.abs(), halfArea).mul(step(v.abs(), halfArea)).mul(cosine.max(0).pow(GLITTER.sharpness));
      }));
    }
    return sum.mul(size.mul(size)).div(footprint);
  };
  // (no glints in the ball's reflection: a grain's glint is far under what it shows of the sand)
  const glint = where(seen, [], float(0), () => mix(glitter(0, 4), glitter(1, 3), between).mul(GLITTER.gain));

  const gathered = vertexColor().rgb.sub(1e-3).max(0), lobe = vec4(uv(0), uv(1));
  const light = turnedLight(TSL, gathered, lobe, bumped, P.light.y).mul(ballShade(TSL, P.ball, P.light.z, p, bumped)).mul(relief);
  return {
    color: vec4(albedo.div(vertexColor().rgb.max(1e-6)).mul(ballSun(TSL, P.ball, P.light.z, p)), 1).mul(base.color),
    normal: cameraViewMatrix.mul(vec4(bumped, 0)).xyz.normalize(),
    emissive: base.emissive.add(albedo.mul(light).mul(1 / Math.PI).add(gathered.mul(P.light.y).mul(glint))),
  };
}
