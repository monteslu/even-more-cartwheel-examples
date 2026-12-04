// erosion: the stones on the sand, ported from mrdoob's Erosion (Codevember 2026 / 19, MIT; see CREDITS),
// materials.js createStone(): dark to brown by each stone's own tone, the bigger nearer the rock, specked, dusted on
// top; lit by the bake's light of the sand where each lies (the light gathered in the vertex colour; its level in
// uv1.x and the stone's tone in uv1.y: a stone's light is not turned, being small) beside the sun.
import { whereOf, gradNoiseNode, turnedLight, ballShade, ballSun, ROCK } from './lib/erosion.mjs';

export const name = 'erostone';
export const params = { light: 'vec4', ball: 'vec4', lod: 'vec4', grads: { texture3d: true, wrap: 'repeat', filter: 'nearest' } };  // grads: the grain noise's gradients (src/world.c)  // lod.x: how many times coarser than the pixel (1; the ball's reflection more)
const STONE = { dark: [.035, .026, .023], brown: [.125, .074, .052], rock: [.25, .155, .105] };

export function surface({ TSL, p: P, base, caster }) {
  if (caster) return {};
  const { vec3, vec4, mix, smoothstep, fwidth, cameraViewMatrix, normalWorldGeometry, positionWorld, uv, vertexColor } = TSL;
  const where = whereOf(TSL), grainNoise = gradNoiseNode(TSL, P.grads, 7);
  const p = positionWorld, n = normalWorldGeometry, footprint = fwidth(p).length().mul(P.lod.x).max(1e-5), tone = uv(1).y;
  const speck = where(footprint.lessThan(.012), [p], vec4(0), q => grainNoise(q.mul(140)));
  const own = mix(vec3(...STONE.dark), vec3(...STONE.brown), tone.clamp(0, 1)), big = mix(own, vec3(...STONE.rock), tone.sub(1).clamp(0, 1));
  const dust = smoothstep(.55, .95, n.y).mul(tone.mul(.16).add(.03)).min(.4);
  const albedo = mix(big.mul(speck.x.mul(.22).add(1)), vec3(...ROCK.sand), dust).toVar();
  const bumped = n.sub(speck.yzw.mul(.012).mul(smoothstep(.003, .012, footprint).oneMinus())).normalize().toVar();
  const gathered = vertexColor().rgb.sub(1e-3).max(0), lobe = vec4(0, 0, 0, uv(1).x);
  const light = turnedLight(TSL, gathered, lobe, bumped, P.light.y).mul(ballShade(TSL, P.ball, P.light.z, p, bumped));
  return {
    color: vec4(albedo.div(vertexColor().rgb.max(1e-6)).mul(ballSun(TSL, P.ball, P.light.z, p)), 1).mul(base.color),
    normal: cameraViewMatrix.mul(vec4(bumped, 0)).xyz.normalize(),
    emissive: base.emissive.add(albedo.mul(light).mul(1 / Math.PI)),
  };
}
