// Run through with-gpu-suite.mjs. A raised slab can hide the lane even
// when all meshes draw and the scene passes the overall contrast check.
import assert from 'node:assert/strict';
import { mkdirSync } from 'node:fs';
import { resolve } from 'node:path';
import { readImage } from '../deps/cartwheel-engine/tools/lib/png.mjs';
import { openCart } from './lib/romdev.mjs';

const dir = resolve('out/skate-runway');
mkdirSync(dir, { recursive: true });

function painted({ w, h, rgba }, x0, x1, y0, y1) {
  let hits = 0, pixels = 0;
  for (let y = Math.round(h*y0); y < h*y1; y++)
    for (let x = Math.round(w*x0); x < w*x1; x++) {
      const i = 4*(y*w+x);
      const r = rgba[i], g = rgba[i+1], b = rgba[i+2];
      if (r > 110 && r > 1.12*g && g > 1.55*b) hits++;
      pixels++;
    }
  return hits / pixels;
}

for (const gpu of ['gl', 'webgpu']) {
  const h = await openCart('skate_auto', { gpu, seed: 1, tag: 'runway-'+gpu, load: {
    preferredSize: { width: 1920, height: 1080 },
    firstCommand: 'env SKATE_PLAYERS=1 SKATE_NO_HUD=1 SKATE_PARK=2'
  }});
  try {
    const shot = resolve(dir, gpu+'.png');
    await h.looks(450, [{ frame: 450, shot }]);
    const img = readImage(shot);
    const left = painted(img, 0, .215, .514, .595);
    const right = painted(img, .785, 1, .514, .595);
    const line = painted(img, .486, .514, .484, .521);
    console.log(gpu, { left, right, line });
    assert.ok(left > .2 && right > .2, 'missing apron suns');
    assert.ok(line > .06, 'hidden centre line');
  } finally { await h.close(); }
}
