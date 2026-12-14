// Hold forward from rest through the speed limit. Check the actual
// wrists and pushing ankle after IK and mirroring, in board coordinates.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { readFileSync, writeFileSync, mkdirSync } from 'node:fs';
import { resolve } from 'node:path';
import { launch } from '../deps/cartwheel-engine/tests/agent/channel.mjs';
import { glPin, wgpuPin, scrubDisplay } from '../deps/cartwheel-engine/tools/lib/wgpu-pin.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const run = spawnSync('node', ['deps/cartwheel-engine/tools/with-gpu-suite.mjs','skate-push','node',process.argv[1]],
    {stdio:'inherit',env:{...process.env,CW_GPU_SUITE_INNER:'1'}});
  process.exit(run.status ?? 1);
}
const pad = resolve('out/skate-push.txt');
mkdirSync('out', {recursive:true});
writeFileSync(pad, `0 0 0 -
10 0 1 -
180 0 0 -
`);
const gpu = process.env.CW_GPU || 'gl';
const pin = gpu === 'webgpu' ? wgpuPin() : glPin();
const env = {...process.env, ...pin?.env, CW_GPU:gpu, SDL_AUDIODRIVER:'dummy', SDL_VIDEODRIVER:'offscreen',
  CW_START_PAUSED:'1', CW_FRAMES:'99999', SKATE_PAD:pad, SKATE_PLAYERS:'1', SKATE_MODE:'0', SKATE_PUSHLOG:'1'};
scrubDisplay(env);
const exe = JSON.parse(readFileSync('build/native/apps/skate_auto.json')).binary;
async function run(skin,goofy) {
  const game = await launch(exe, [], {...env,SKATE_GOOFY:String(goofy),SKATE_SKIN:String(skin)}, {timeoutMs:60000});
  try {
    await game.call('step 195',180000);
    const frames = new Map();
    for (const line of game.output().split('\n')) {
      if (!line.startsWith('push-pose ')) continue;
      const [time,speed,phase,weight,x,y,z,hand,other,slip] = line.split(' ').slice(1).map(Number);
      frames.set(Math.round(time*60),{speed,phase,weight,x,y,z,lead:hand-other,slip});
    }
    const strokes = [];
    let worst = 0, pulses = 0;
    for (let i=11;i<=180;i++) {
      const f=frames.get(i), prev=frames.get(i-1);
      assert.ok(f && prev,'missing pose at '+i);
      if (f.slip>=0) {
        assert.ok(f.slip<.006 && (goofy ? -f.z : f.z)>.18,'pavement contact at '+i);
        if (prev.slip<0) strokes.push({first:i});
        strokes.at(-1).last=i;
      }
      if (f.speed>=8.95 && f.weight<1) {
        worst=Math.max(worst,Math.hypot(f.x-prev.x,f.y-prev.y,f.z-prev.z));
        assert.ok(f.weight<=prev.weight,'interrupted return at '+i);
        if (f.phase>0 && prev.weight===0) pulses++;
      }
    }
    assert.ok(pulses>0 && worst<.10,'cruise ankle step '+worst);
    assert.equal(strokes.length,4);
    for (const {first,last} of strokes) {
      const toeOff = Array.from({length:5},(_,j)=>frames.get(last+j).lead);
      assert.ok(frames.get(first).lead<-.15,'pushing arm should start behind at '+first);
      assert.ok(Math.max(...toeOff)>.06,'pushing arm should swing ahead at '+last);
    }
    console.log(gpu,skin,goofy?'goofy':'regular',strokes.length,'pushes, peak return step mm',Math.round(worst*1000));
  } finally { game.close(); }
}
for (let skin=0;skin<4;skin++) for (const goofy of [0,1]) await run(skin,goofy);
