// Run under with-gpu-suite.mjs. Compare the same four-player run with and
// without the HUD. The rider lane must stay clear when text doubles in size.
import assert from 'node:assert/strict';
import {mkdirSync} from 'node:fs';
import {resolve} from 'node:path';
import {openCart} from './lib/romdev.mjs';
import {readImage} from '../deps/cartwheel-engine/tools/lib/png.mjs';

const gpu=process.argv[2] || 'gl';
const dir=resolve('out/skate-hud/'+gpu);
mkdirSync(dir,{recursive:true});
async function capture(visible) {
  const env='env SKATE_QUALITY=3 SKATE_PLAYERS=4 SKATE_MODE=2 SKATE_PARK=2';
  const h=await openCart('skate_auto',{gpu,seed:1,tag:'skate-hud-'+gpu+'-'+Number(visible),
    load:{preferredSize:{width:1280,height:720},firstCommand:env+(visible?'':' SKATE_NO_HUD=1')}});
  const images=[];
  try {
    await h.step(50);
    for(const [scale,frames] of [[1,105],[2,190]]) {
      await h.command('text scale '+scale);
      const shot=resolve(dir,(visible?'overlay':'clean')+scale+'.png');
      await h.looks(frames,[{frame:frames,shot}]);
      assert.equal(await h.read('game.players'),4);
      assert.equal(await h.read('text.scale'),scale);
      for(const name of ['cw.three.missing','cw.three.undrawn']) assert.equal(await h.read(name),0);
      images.push(readImage(shot));
    }
  } finally { await h.close(); }
  return images;
}
const clean=await capture(false), overlay=await capture(true);
for(let i=0;i<2;i++) {
  const {w,h,rgba}=overlay[i];
  assert.equal(w,clean[i].w);
  assert.equal(h,clean[i].h);
  for(let seat=0;seat<4;seat++) {
    // Fractions within one player's viewport. The score is the positive
    // control so a missing overlay cannot give a false pass.
    function changed(x0,y0,x1,y1) {
      const left=(seat%2)*w/2, top=Math.floor(seat/2)*h/2;
      let n=0, hits=0;
      for(let y=Math.ceil(top+y0*h/2);y<top+y1*h/2;y++)
        for(let x=Math.ceil(left+x0*w/2);x<left+x1*w/2;x++) {
          const p=4*(y*w+x), b=clean[i].rgba;
          if(Math.abs(rgba[p]-b[p])+Math.abs(rgba[p+1]-b[p+1])+Math.abs(rgba[p+2]-b[p+2])>45) hits++;
          n++;
        }
      return hits/n;
    }
    const score=changed(.04,.05,.19,.14), rider=changed(.35,.46,.65,.73);
    console.log(gpu,'scale',i+1,'seat',seat+1,{score,rider});
    assert.ok(score>.3,'score missing');
    assert.ok(rider<.005,'overlay covers the rider');
  }
}
