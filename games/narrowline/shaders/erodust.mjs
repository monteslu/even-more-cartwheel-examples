// narrowline: the dust the ball raises, ported from mrdoob's Erosion (Codevember 2026 / 19, MIT; see CREDITS),
// ball.js: soft puffs, thinner at the edge and in clouds that change as they age, thinning as they drift and fading
// out; the sand's colour half again as light as what is round the ball (`light`, src/fx.c). uv is the puff's corner
// (-1 to 1), uv1 its age (0 to 1) and which it is.

export const name = 'erodust';
export const params = { light: 'vec4' };

export function surface({ TSL, p: P, base, caster }) {
  if (caster) return {};
  const { float, vec3, vec4, mx_noise_float, smoothstep, uv } = TSL;
  const at = uv(0), life = uv(1).x, which = uv(1).y;
  const opacity = smoothstep(.05, 1, at.length()).oneMinus().mul(mx_noise_float(vec3(at.mul(2.1), which.add(life.mul(1.5)))).mul(.9).add(.55).clamp(0, 1))
    .mul(life.oneMinus().max(0).pow(1.5)).mul(smoothstep(0, .06, life)).mul(.13);
  return { color: base.color, emissive: base.emissive.add(P.light.xyz), opacity: base.opacity.mul(opacity) };
}
