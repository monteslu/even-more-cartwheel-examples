// Run through the GPU suite lock. Check both posed soles against the
// rotating board, including the wheels, during the middle of each trick.
import { spawnSync } from 'node:child_process';
import { readFileSync, writeFileSync, mkdirSync } from 'node:fs';
import { resolve } from 'node:path';
import { launch } from '../deps/cartwheel-engine/tests/agent/channel.mjs';
import { glPin, wgpuPin, scrubDisplay } from '../deps/cartwheel-engine/tools/lib/wgpu-pin.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const run = spawnSync('node', ['deps/cartwheel-engine/tools/with-gpu-suite.mjs','skate-flips','node',process.argv[1]],
    {stdio:'inherit',env:{...process.env,CW_GPU_SUITE_INNER:'1'}});
  process.exit(run.status ?? 1);
}
const directions = [[0,0],[0,1],[0,-1],[-1,0],[1,0],[-1,1],[1,1],[-1,-1],[1,-1]];
const pad = resolve('out/skate-flips.txt');
mkdirSync('out', {recursive:true});
writeFileSync(pad, directions.map(([x,y],i) => {
  const t = 20+90*i;
  return `${t} 0 0 o\n${t+24} ${x} ${y} f\n${t+25} 0 0 -\n`;
}).join(''));
const gpu = process.env.CW_GPU || 'gl';
const pin = gpu === 'webgpu' ? wgpuPin() : glPin();
const env = {...process.env, ...pin?.env, CW_GPU:gpu, SDL_AUDIODRIVER:'dummy', SDL_VIDEODRIVER:'offscreen',
  CW_START_PAUSED:'1', CW_FRAMES:'99999', SKATE_PAD:pad, SKATE_PLAYERS:'1', SKATE_MODE:'0', SKATE_FLIPLOG:'1'};
scrubDisplay(env);
const exe = JSON.parse(readFileSync('build/native/apps/skate_auto.json')).binary;
const game = await launch(exe, [], env, {timeoutMs:60000});
try {
  await game.call('step 820',180000);
  const rows = game.output().split('\n').filter(l=>l.startsWith('flip-gap ')).map(l=>l.split(' ').slice(1).map(Number));
  for (const i of directions.keys()) {
    const frames = rows.filter(([id,t,len])=>id===i && t/len>=.20 && t/len<=.72);
    const gap = Math.min(...frames.flatMap(r=>r.slice(3,5)));
    const caught = rows.find(([id,t,len]) => id===i && t===len-3);
    const settled = rows.find(([id,t,len]) => id===i && t===len-1);
    const contact = caught && settled && Math.abs(caught[6]) < .005 && caught[5] > .012 &&
      Math.abs(settled[5]) < .015 && Math.abs(settled[6]) < .005;
    console.log(gpu,i,frames.length,'frames, clearance mm',Math.round(1000*gap),'rear-first catch',!!contact);
    if (!contact) console.log('catch',caught,'settle',settled);
    if (new Set(frames.map(r=>r[1])).size < 10 || !(gap > .01) || !contact) process.exitCode = 1;
  }
} finally { game.close(); }
