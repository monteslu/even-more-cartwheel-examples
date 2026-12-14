// Run through with-gpu-suite.mjs. Watch the two seating blocks on either
// side of the idle skater and use the fixed canopy to detect camera drift.
import assert from 'node:assert/strict';
import { mkdirSync } from 'node:fs';
import { resolve } from 'node:path';
import { readImage } from '../deps/cartwheel-engine/tools/lib/png.mjs';
import { openCart } from './lib/romdev.mjs';

const dir = resolve('out/skate-grandstand');
mkdirSync(dir, { recursive: true });

function motion(a, b, x0, x1, y0, y1) {
  const { w, h } = a;
  let n = 0, moved = 0;
  for (let y = Math.round(y0*h); y < Math.round(y1*h); y++)
    for (let x = Math.round(x0*w); x < Math.round(x1*w); x++) {
      const p = (y*w+x)*4;
      const diff = Math.abs(a.rgba[p]-b.rgba[p]) + Math.abs(a.rgba[p+1]-b.rgba[p+1]) + Math.abs(a.rgba[p+2]-b.rgba[p+2]);
      if (diff > 50) moved++;
      n++;
    }
  return moved/n;
}

for (const gpu of process.argv.length > 2 ? process.argv.slice(2) : ['gl', 'webgpu']) {
  const h = await openCart('skate_auto', { gpu, seed: 1, tag: 'grandstand-'+gpu, load: {
    preferredSize: { width: 1920, height: 1080 },
    firstCommand: 'env SKATE_QUALITY=3 SKATE_NO_HUD=1 SKATE_PLAYERS=1 SKATE_MODE=0 SKATE_IDLE=1 SKATE_PARK=2 SKATE_VIEWCAM=12.65,4.6,10,13,1.1'
  }});
  try {
    let first;
    for (const frames of [84, 24, 26]) {
      await h.step(frames);
      const tick = await h.read('game.tick');
      const path = resolve(dir, gpu+'-'+tick+'.png');
      await h.shot(path);
      assert.equal(await h.read('game.park'), 2);
      for (const field of ['cw.three.undrawn', 'cw.three.missing']) assert.equal(await h.read(field), 0, field);
      const img = readImage(path);
      if (!first) { first = img; continue; }
      const left = motion(first, img, .34, .41, .363, .51);
      const right = motion(first, img, .59, .69, .363, .51);
      const canopy = motion(first, img, .31, .44, .25, .34);
      console.log(gpu, tick, { left, right, canopy });
      assert.ok(canopy < .01, 'camera or canopy moved');
      assert.ok(left > .07 && right > .07, 'missing or motionless spectators');
    }
  } finally { await h.close(); }
}
