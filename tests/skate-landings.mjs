// Run under with-gpu-suite.mjs. Turn during a flat ollie, release the stick
// and measure the drawn nose against the rolling direction through touchdown.
import assert from 'node:assert/strict';
import {readFileSync,writeFileSync,mkdirSync} from 'node:fs';
import {resolve} from 'node:path';
import {launch} from '../deps/cartwheel-engine/tests/agent/channel.mjs';
import {glPin,wgpuPin,scrubDisplay} from '../deps/cartwheel-engine/tools/lib/wgpu-pin.mjs';

const exe=JSON.parse(readFileSync('build/native/apps/skate_auto.json')).binary;
mkdirSync('out',{recursive:true});
const pad=resolve('out/landing-'+process.pid+'.txt');
async function run(gpu,skin,goofy,spin,slide=false) {
  writeFileSync(pad,`0 0 1 -
73 0 0 o
96 0 0 -
102 ${Math.sign(spin)} 0 -
${102+Math.abs(spin)} 0 0 -
${slide ? "151 0 0 i" : ""}
`);
  const pin=gpu==='gl'?glPin():wgpuPin();
  const env={...process.env,...pin?.env,CW_GPU:gpu,SDL_AUDIODRIVER:'dummy',SDL_VIDEODRIVER:'offscreen',
    CW_START_PAUSED:'1',CW_FRAMES:'99999',SKATE_PAD:pad,SKATE_SKIN:String(skin),SKATE_GOOFY:String(goofy),
    SKATE_PLAYERS:'1',SKATE_MODE:'0',SKATE_LANDLOG:'1',SKATE_CARVELOG:'1'};
  scrubDisplay(env);
  const game=await launch(exe,[],env,{timeoutMs:60000});
  try {
    await game.call('step 190',180000);
    const frames=new Map(), wheels=new Map();
    for (const line of game.output().split('\n')) {
      if (line.startsWith('carve-pose ')) {
        const [tick,,,,gap]=line.split(' ').slice(1).map(Number);
        wheels.set(tick,gap);
      }
      if (!line.startsWith('landing ')) continue;
      const [tick,state,sketch,x,z,fx,fz,speed,chest,hip,foot]=line.split(' ').slice(1).map(Number);
      frames.set(tick,{state,sketch,speed,chest,hip,foot,fx,error:Math.atan2(x*fz-z*fx,x*fx+z*fz)});
    }
    const air=frames.get(154), hit=frames.get(155);
    assert.equal(air.state,1);
    assert.equal(hit.state,0);
    assert.equal(hit.sketch,Number(Math.abs(spin)>=7));
    assert.equal(hit.fx,Math.abs(spin)===20 ? 1 : -1);
    assert.ok(Math.abs(hit.speed-5.78059*(slide ? .55 : hit.sketch ? .7 : 1))<.001,'landing penalty changed');
    if (spin) assert.ok(Math.abs(hit.error)>.25,'missing initial drift');
    let peak=0;
    for(let tick=155;tick<=176;tick++) {
      const f=frames.get(tick);
      assert.ok(f.foot<.005 && wheels.get(tick)<.005,'lost contact at '+tick);
      if(tick===155) continue;
      const prev=frames.get(tick-1);
      peak=Math.max(peak,Math.abs(f.error-prev.error));
      assert.ok(Math.abs(f.error)<=Math.abs(prev.error)+.001,'drift grew');
    }
    assert.ok(peak<.15 && Math.abs(frames.get(169).error)<.001,'board snapped or failed to straighten');
    assert.ok(frames.get(164).hip<hit.hip-.13,'no compression');
    const turn=(frames.get(159).chest-air.chest)*(goofy?-1:1);
    if (hit.sketch) assert.ok(turn*hit.error<-.085,'shoulders failed to counter the skid');
    console.log(gpu,skin,goofy,spin,slide,'peak degrees/tick',(peak*180/Math.PI).toFixed(2));
  } finally {game.close();}
}
for(const gpu of process.argv.length>2?process.argv.slice(2):['gl','webgpu'])
  for(const [i,spin] of [9,-9,-9,9,7,-7,-7,7,20,5,0].entries()) await run(gpu,i%4,(i>>1)%2,spin,i<4);
