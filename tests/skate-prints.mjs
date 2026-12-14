// Native strip.mjs holds the GPU suite lock. Use the same seat and flip
// for every rider so only the rider print changes between trucks.
import assert from 'node:assert/strict';
import {spawnSync} from 'node:child_process';
import {mkdirSync,writeFileSync} from 'node:fs';
import {resolve} from 'node:path';
import {readImage} from '../deps/cartwheel-engine/tools/lib/png.mjs';

const dir=resolve('out/skate-prints');
mkdirSync(dir,{recursive:true});
const pad=resolve(dir,'flip.txt');
writeFileSync(pad,'0 0 0 -\n10 0 1 -\n90 0 0 -\n110 0 0 o\n128 0 0 -\n132 0 0 f\n134 0 0 -\n');
const files=['kai','nova','dex','marlo'].map(name=>resolve(dir,name+'.png'));
const args=[];
for (const [i,file] of files.entries()) {
  if (i) args.push('--');
  args.push(file,'skate_auto','139,146','CW_FRAMES=99999','SKATE_PAD='+pad,
    'SKATE_VIEWCAM=88,1,2.6,35,.36','SKATE_PLAYERS=1','SKATE_SKIN='+i,
    'SKATE_MODE=0','CROP=710x450','CW_GPU='+(process.env.CW_GPU || 'gl'));
}
const run=spawnSync('node',['games/skate/tools/strip.mjs',...args],{stdio:'inherit'});
assert.equal(run.status,0);
const images=files.map(readImage);
function sample({w,h,rgba},x0,y0,x1,y1) {
  assert.equal(w,1420);
  assert.equal(h,450);
  const pixels=[];
  for(let y=y0;y<y1;y++) for(let x=x0;x<x1;x++) {
    const i=(y*w+x)*4;
    pixels.push([rgba[i],rgba[i+1],rgba[i+2]]);
  }
  return pixels;
}
const prints=images.map(img=>sample(img,231,296,329,350));
for(let i=0;i<images.length;i++) {
  // Second frame, grip side. Both orange marks must clear the dark tape.
  const orange=([r,g,b])=>r>50 && r>2*g && r>2*b;
  const tail=sample(images[i],780,302,834,392).filter(orange).length;
  const nose=sample(images[i],1190,192,1249,272).filter(orange).length;
  console.log(files[i],{tail,nose});
  assert.ok(tail>180 && nose>120,'lost orientation marks');
  for(let j=0;j<i;j++) {
    const changed=prints[i].filter((rgb,k)=>rgb.some((v,c)=>Math.abs(v-prints[j][k][c])>32));
    assert.ok(changed.length>prints[i].length*.2,'two riders share a print');
  }
}
