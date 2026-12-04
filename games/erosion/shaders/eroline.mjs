// erosion: the lines across the slot (the start line and the checkpoints, src/fx.c): a pale band of raked sand, lit
// by the engine's sun (its shadow map the canyon's) and the bake's light where it lies (the material's emissive),
// in the ball's shadow where the ball stands between it and the sun (lib/erosion.mjs ballSun()).
import { ballSun } from './lib/erosion.mjs';

export const name = 'eroline';
export const params = { light: 'vec4', ball: 'vec4' };  // light: as the sand's (z: the ball shown); ball: its middle and radius

export function surface({ TSL, p: P, base, caster }) {
  if (caster) return {};
  const { vec4, positionWorld } = TSL;
  const lit = ballSun(TSL, P.ball, P.light.z, positionWorld);
  return { color: base.color.mul(vec4(lit, lit, lit, 1)) };
}
