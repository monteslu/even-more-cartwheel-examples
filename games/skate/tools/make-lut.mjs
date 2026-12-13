// The game's colour grade (PostProcess grade, a .cube 3D LUT read after the tone curve): a gentle S-curve on each
// channel (the mid tones steeper, nothing clipped: deeper shade, brighter light) and a little more saturation.
//   node games/skate/tools/make-lut.mjs   (writes games/skate/assets/grade.cube)
import { writeFileSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

const N = 17, S = 0.6, SAT = 1.1;
const curve = (c) => c + S * (c * c * (3 - 2 * c) - c);
const lines = ['TITLE "skate grade"', `LUT_3D_SIZE ${N}`, 'DOMAIN_MIN 0 0 0', 'DOMAIN_MAX 1 1 1'];
for (let b = 0; b < N; b++)
  for (let g = 0; g < N; g++)
    for (let r = 0; r < N; r++) {
      let c = [r, g, b].map((x) => curve(x / (N - 1)));
      const y = 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2];
      c = c.map((x) => Math.min(1, Math.max(0, y + (x - y) * SAT)));
      lines.push(c.map((x) => x.toFixed(6)).join(' '));
    }
writeFileSync(join(dirname(fileURLToPath(import.meta.url)), '..', 'assets', 'grade.cube'), lines.join('\n') + '\n');

// Civic Plaza catches the same morning sky in the stone and windows.
// Give that compressed middle range a steeper curve while preserving
// both extremes. Ease the blues back into the shaded concrete.
const plaza = lines.slice(0, 4);
plaza[0] = 'TITLE "Civic Plaza"';
for (let b = 0; b < N; b++)
  for (let g = 0; g < N; g++)
    for (let r = 0; r < N; r++) {
      const c = [r, g, b].map((x, i) => {
        const v = x / (N - 1);
        const bend = v * v / (v * v + (1 - v) * (1 - v));
        return .21 * v + .79 * bend + [0, .008, .025][i] * (1 - bend);
      });
      plaza.push(c.map((x) => x.toFixed(6)).join(' '));
    }
writeFileSync(join(dirname(fileURLToPath(import.meta.url)), '..', 'assets', 'plaza.cube'), plaza.join('\n') + '\n');

// Sunnyside faces into the afternoon sun. Preserve colour in the
// rider's shaded clothing, then separate the warm midtones from the
// highlights on the concrete. Keep black and white anchored.
const coast = lines.slice(0, 4);
coast[0] = 'TITLE "Sunnyside"';
for (let b = 0; b < N; b++)
  for (let g = 0; g < N; g++)
    for (let r = 0; r < N; r++) {
      const c = [r, g, b].map((x, i) => {
        const v = x / (N - 1);
        const contrast = v * v / (v * v + (1 - v) * (1 - v));
        const fill = [0.40, 0.51, 0.66][i] * v * (1 - v) ** 6;
        return .18 * v + .82 * contrast + fill;
      });
      coast.push(c.map((x) => x.toFixed(6)).join(' '));
    }
writeFileSync(join(dirname(fileURLToPath(import.meta.url)), '..', 'assets', 'coast.cube'), coast.join('\n') + '\n');
