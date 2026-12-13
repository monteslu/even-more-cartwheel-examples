// Run with with-gpu-suite.mjs. Follow the first turquoise cabin through
// the top of the wheel from a stationary rider's camera.
import assert from 'node:assert/strict';
import { mkdirSync } from 'node:fs';
import { resolve } from 'node:path';
import { openCart } from './lib/romdev.mjs';
import { readImage } from '../deps/cartwheel-engine/tools/lib/png.mjs';

const dir = resolve('out/skate-pier');
mkdirSync(dir,{recursive:true});
function cabin(path,tick) {
  const {w,h,rgba} = readImage(path);
  const phase = tick*2*Math.PI/(84*60);
  // Projected axle, wheel radius and cabin drop at this camera angle.
  const cx = .455-.169*Math.sin(phase), cy = .519-.286*Math.cos(phase);
  let count = 0, sum = 0;
  for (let y=Math.round(h*(cy-.04)); y<h*(cy+.04); y++) {
    for (let x=Math.round(w*(cx-.018)); x<w*(cx+.018); x++) {
      const p = (y*w+x)*4;
      if (rgba[p+2]>rgba[p]+15 && rgba[p+1]>rgba[p]+14 && rgba[p+2]<152) {
        count++;
        sum += x;
      }
    }
  }
  assert.ok(count>w*h*.00016,`turquoise cabin missing at tick ${tick}`);
  return sum/count/w;
}
for (const gpu of process.argv.length>2 ? process.argv.slice(2) : ['gl','webgpu']) {
  const h = await openCart('skate_auto',{gpu,tag:'pier',load:{
    preferredSize:{width:1920,height:1080},
    firstCommand:'env SKATE_QUALITY=3 SKATE_NO_HUD=1 SKATE_PLAYERS=1 SKATE_MODE=0 SKATE_IDLE=1 SKATE_PARK=0 SKATE_VIEWCAM=180,-7.3,7,20,2.6'
  }});
  try {
    let last;
    for (const frames of [84,120,120]) {
      await h.step(frames);
      const tick = await h.read('game.tick');
      const path = resolve(dir,`${gpu}-${tick}.png`);
      await h.shot(path);
      for (const field of ['cw.three.undrawn','cw.three.missing']) assert.equal(await h.read(field),0,field);
      const x = cabin(path,tick);
      if (last !== undefined) assert.ok(last-x>.017 && last-x<.032,'cabin motion');
      console.log(gpu,tick,x);
      last = x;
    }
    for (const park of [1,0]) {
      await h.command(`run ${park} 0 1`);
      await h.step(160);
      assert.equal(await h.read('game.park'),park);
      assert.equal(await h.read('cw.three.missing'),0);
      if (!park) {
        const path = resolve(dir,gpu+'-reload.png');
        await h.shot(path);
        cabin(path,await h.read('game.tick'));
      }
    }
  } finally { await h.close(); }
}
