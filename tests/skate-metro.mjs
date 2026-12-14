// Run under with-gpu-suite.mjs. Hold the camera on the long viaduct
// and compare the departing train with the stationary girder below it.
import assert from 'node:assert/strict';
import { mkdirSync } from 'node:fs';
import { resolve } from 'node:path';
import { readImage } from '../deps/cartwheel-engine/tools/lib/png.mjs';
import { openCart } from './lib/romdev.mjs';

const dir = resolve('out/skate-metro');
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
  const h = await openCart('skate_auto', { gpu, seed: 1, tag: 'metro-'+gpu, load: {
    preferredSize: { width: 1280, height: 720 },
    firstCommand: 'env SKATE_QUALITY=3 SKATE_NO_HUD=1 SKATE_PLAYERS=1 SKATE_MODE=0 SKATE_IDLE=1 SKATE_PARK=3 SKATE_VIEWCAM=78,4,7,19,1.8'
  }});
  try {
    let first;
    for (const frames of [84, 120]) {
      await h.step(frames);
      const tick = await h.read('game.tick');
      const path = resolve(dir, gpu+'-'+tick+'.png');
      await h.shot(path);
      assert.equal(await h.read('game.park'), 3);
      for (const field of ['cw.three.undrawn', 'cw.three.missing']) assert.equal(await h.read(field), 0, field);
      const img = readImage(path);
      if (!first) { first = img; continue; }
      const train = motion(first, img, .32, .73, .16, .30);
      const bridge = motion(first, img, .32, .73, .35, .435);
      console.log(gpu, tick, { train, bridge });
      assert.ok(bridge < .01, 'camera or viaduct moved');
      assert.ok(train > .2, 'missing or stationary train');
    }
    // Returning from another park must rebuild both the cars and lights.
    for (const park of [1, 3]) {
      await h.command('run '+park+' 0 1');
      await h.step(160);
      assert.equal(await h.read('game.park'), park);
      for (const field of ['cw.three.undrawn', 'cw.three.missing']) assert.equal(await h.read(field), 0, field);
    }
  } finally { await h.close(); }
}
