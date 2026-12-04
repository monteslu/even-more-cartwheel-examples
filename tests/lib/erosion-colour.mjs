// erosion: the canyon's colour, judged on a frame (tests/erosion-colour.mjs, tests/erosion-compare.mjs): at most BAD_SHARE
// of its pixels clipped (luma under 24 or over 232) or grey (chroma under 16), and a mean warmth (red less blue, 0-255,
// over every pixel) of at least WARM; and 0.76.1's black-and-white picture made from a frame, for the controls.
export const BAD_SHARE = 0.15, WARM = 45;

export function judge(rgb, n) {
  let bad = 0, warm = 0;
  for (let i = 0; i < n; i++) {
    const r = rgb[i * 3], g = rgb[i * 3 + 1], b = rgb[i * 3 + 2], l = 0.2126 * r + 0.7152 * g + 0.0722 * b;
    if (l < 24 || l > 232 || Math.max(r, g, b) - Math.min(r, g, b) < 16) bad++;
    warm += r - b;
  }
  const share = bad / n, mean = warm / n;
  return { share, warm: mean, ok: share <= BAD_SHARE && mean >= WARM, text: `${(share * 100).toFixed(1)}% clipped or grey (at most ${BAD_SHARE * 100}%), warmth ${mean.toFixed(1)} (at least ${WARM})` };
}

// 0.76.1's picture: luma alone, its contrast raised three times about a middle grey
export function blackAndWhite(rgb, n) {
  const out = Buffer.alloc(n * 3);
  for (let i = 0; i < n; i++) {
    const l = 0.2126 * rgb[i * 3] + 0.7152 * rgb[i * 3 + 1] + 0.0722 * rgb[i * 3 + 2], v = Math.max(0, Math.min(255, (l - 115) * 3 + 128));
    out[i * 3] = v, out[i * 3 + 1] = v * 0.97, out[i * 3 + 2] = v * 0.92;
  }
  return out;
}
