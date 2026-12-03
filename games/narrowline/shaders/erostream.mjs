// narrowline: the sand streams, ported from mrdoob's Erosion (Codevember 2026 / 19, MIT; see CREDITS), streams.js:
// five threads to a stream, wandering apart as they fall, each broken into dashes of grains streaking down at the
// speed such fine sand falls, a little haze about them, the flow coming and going (a change at the lip reaching each
// point as long after as the sand takes to fall there), thinning as they spread. Lit as his: the sun where the
// shadow map lets it through (here the engine's sun on a Lambert ribbon that faces it, so its colour carries the
// grains' share, scattered forwards by his phase), and a little light from above everywhere (`sky`); added to the
// frame. Its ribbons are turned to the camera by src/fx.c: uv is (how far across the ribbon, metres; how far the
// sand has fallen, metres), uv1 the stream's (seed, flow).
import { ROCK, cameraAt, sunDirection } from './lib/erosion.mjs';

export const name = 'erostream';
export const params = { look: 'vec4', sky: 'vec4' };  // look: x unused, y the time (s); sky: the light from above (rgb)

const FALL = 2.4;

export function surface({ TSL, p: P, base, caster }) {
  if (caster) return {};
  const { float, vec3, vec4, exp, mx_noise_float, smoothstep, normalize, dot, positionWorld, uv } = TSL;
  const d = uv(0).y, a = uv(0).x, seed = uv(1).x, flow = uv(1).y, time = P.look.y;
  const spread = x => x.max(0).pow(.75).mul(.014).add(.005);
  const sigma = spread(d);
  let threads = float(0);
  for (let k = 0; k < 5; k++) {
    const wander = mx_noise_float(vec3(d.mul(.35), seed.add(k * 7.1), time.mul(.05))).mul(sigma.mul(1.4));
    const offset = float((k - 2) * .55).mul(sigma).add(wander), width = sigma.mul(.3).add(.0012);
    const dashes = smoothstep(-.2, .45, mx_noise_float(vec3(seed.add(k * 3.3), d.sub(time.mul(FALL)).mul(.9), k * 1.7)));
    threads = threads.add(exp(a.sub(offset).div(width).pow(2).negate()).mul(dashes).mul([1, .8, .65, .5, .4][k]));
  }
  const haze = exp(a.div(sigma.mul(1.5)).pow(2).negate()).mul(.12);
  const streak = mx_noise_float(vec3(a.mul(70), d.sub(time.mul(FALL)).mul(2.5), seed)).mul(.45).add(.6).max(0);
  const pulse = smoothstep(-.35, .35, mx_noise_float(vec3(time.sub(d.div(FALL)).mul(.11), seed, 0)));
  const thinning = smoothstep(0, .4, d).mul(.6).add(.4).mul(float(1).div(sigma.div(.004).sqrt()));
  const cover = threads.add(haze).mul(streak).mul(pulse).mul(thinning).mul(flow).mul(.055);
  // (his phase: the sun scattered forwards more than back)
  const toSun = normalize(vec3(sunDirection.x, sunDirection.y, sunDirection.z));
  const view = cameraAt(TSL).sub(positionWorld).normalize(), cosine = dot(view, toSun).negate();
  const g = .35, phase = float((1 - g * g) / (4 * Math.PI)).div(float(1 + g * g).sub(cosine.mul(2 * g)).pow(1.5)).mul(.8).add(.2 / (4 * Math.PI));
  const sand = vec3(...ROCK.sand).mul(cover);
  // (a Lambert surface facing the sun sends colour / pi of the sun's irradiance: his sunlight x lit x phase)
  return { color: vec4(sand.mul(phase).mul(Math.PI), 1).mul(base.color), emissive: base.emissive.add(P.sky.xyz.mul(sand)), opacity: base.opacity };
}
