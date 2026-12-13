// Replay all nine grabs, measuring knuckles in the drawn deck's frame.
// Alternate regular and goofy to exercise the mirrored hand joints too.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { readFileSync, writeFileSync, mkdirSync } from 'node:fs';
import { resolve } from 'node:path';
import { launch } from '../deps/cartwheel-engine/tests/agent/channel.mjs';
import { glPin, wgpuPin, scrubDisplay } from '../deps/cartwheel-engine/tools/lib/wgpu-pin.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const run = spawnSync('node', ['deps/cartwheel-engine/tools/with-gpu-suite.mjs','skate-grabs','node',process.argv[1]],
    {stdio:'inherit',env:{...process.env,CW_GPU_SUITE_INNER:'1'}});
  process.exit(run.status ?? 1);
}
const directions = [[0,0],[0,1],[0,-1],[-1,0],[1,0],[-1,1],[1,1],[-1,-1],[1,-1]];
const pad = resolve('out/skate-grabs.txt');
mkdirSync('out', {recursive:true});
writeFileSync(pad, directions.map(([x,y],i) => {
  const t = 20+90*i;
  return `${t} 0 0 o\n${t+24} ${x} ${y} g\n${t+47} 0 0 -\n`;
}).join(''));
const gpu = process.env.CW_GPU || 'gl';
const pin = gpu === 'webgpu' ? wgpuPin() : glPin();
const env = {...process.env, ...pin?.env, CW_GPU:gpu, SDL_AUDIODRIVER:'dummy', SDL_VIDEODRIVER:'offscreen',
  CW_START_PAUSED:'1', CW_FRAMES:'99999', SKATE_PAD:pad, SKATE_PLAYERS:'1', SKATE_MODE:'0', SKATE_GRABLOG:'1'};
scrubDisplay(env);
const exe = JSON.parse(readFileSync('build/native/apps/skate_auto.json')).binary;
const hands = [[0],[0],[1],[0],[1],[0],[1],[0,1],[1]];
for (let skin=0;skin<4;skin++) {
  const game = await launch(exe, [], {...env, SKATE_SKIN:String(skin), SKATE_GOOFY:String(skin%2)}, {timeoutMs:60000});
  try {
    await game.call('step 820',180000);
    const rows = game.output().split('\n').filter(l=>l.startsWith('grab-gap ')).map(l=>l.split(' ').slice(1).map(Number));
    for (const i of directions.keys()) {
      for (const h of hands[i]) {
        const frames = rows.filter(([id,hand])=>id===i && h===hand);
        const peak = Math.max(...frames.map(([,,,x,y,z])=>Math.hypot(x,y,z)));
        assert.ok(new Set(frames.map(row=>row[2])).size >= 10, 'short hold '+i);
        assert.ok(peak < .005, 'missed grip on rider '+skin+' grab '+i+' hand '+h+' by '+peak);
        console.log(gpu,skin,i,h,frames.length,'peak mm',(1000*peak).toFixed(2));
      }
    }
  } finally { game.close(); }
}
