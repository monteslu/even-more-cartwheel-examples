// Replay a coast into a foot brake, recovery and a reversal from pushing.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { readFileSync, writeFileSync, mkdirSync } from 'node:fs';
import { resolve } from 'node:path';
import { launch } from '../deps/cartwheel-engine/tests/agent/channel.mjs';
import { glPin, wgpuPin, scrubDisplay } from '../deps/cartwheel-engine/tools/lib/wgpu-pin.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const run = spawnSync('node', ['deps/cartwheel-engine/tools/with-gpu-suite.mjs','skate-brake','node',process.argv[1]],
    {stdio:'inherit',env:{...process.env,CW_GPU_SUITE_INNER:'1'}});
  process.exit(run.status ?? 1);
}
const pad = resolve('out/skate-brake.txt');
mkdirSync('out', {recursive:true});
writeFileSync(pad, `0 0 0 -
10 0 1 -
90 0 0 -
110 0 -1 -
162 0 0 -
183 0 1 -
199 0 -1 -
221 0 1 -
239 0 0 -
`);
const gpu = process.env.CW_GPU || 'gl';
const pin = gpu === 'webgpu' ? wgpuPin() : glPin();
const env = {...process.env, ...pin?.env, CW_GPU:gpu, SDL_AUDIODRIVER:'dummy', SDL_VIDEODRIVER:'offscreen',
  CW_START_PAUSED:'1', CW_FRAMES:'99999', SKATE_PAD:pad, SKATE_PLAYERS:'1', SKATE_MODE:'0', SKATE_BRAKELOG:'1'};
scrubDisplay(env);
const exe = JSON.parse(readFileSync('build/native/apps/skate_auto.json')).binary;
async function run(goofy) {
  const game = await launch(exe, [], {...env,SKATE_GOOFY:String(goofy)}, {timeoutMs:60000});
  try {
    await game.call('step 255',180000);
    const rows = game.output().split('\n').filter(l=>l.startsWith('brake-pose ')).map(l=>l.split(' ').slice(1).map(Number));
    const frames = new Map(rows.map(([t,...pose]) => [Math.round(t*60)-1,pose]));
    const side = goofy ? -1 : 1;
    let worst = 0;
    for (let i=109; i<=240; i++) {
      const [pressure,weight,x,y,z,hips,err] = frames.get(i);
      assert.ok(err<.005, 'leg missed its target at '+i);
      if ((i>=119 && i<162) || (i>=208 && i<221)) {
        assert.equal(pressure,1);
        assert.equal(weight,1);
        assert.ok(hips>.05 && x<-.05 && side*z>.20,'weight or shoe placement at '+i);
        worst = Math.max(worst,Math.abs(y));
      }
      if (i>=199 && i<=228) assert.ok(side*z>.20,'foot crossed deck on reversal at '+i);
      if (i>109) {
        const prev = frames.get(i-1);
        assert.ok(Math.hypot(x-prev[2],y-prev[3],z-prev[4])<.10,'shoe jumped at '+i);
      }
    }
    assert.ok(worst<.003,'braking shoe missed pavement by '+worst);
    for (const i of [113,167]) assert.ok(frames.get(i)[3]>.16,'shoe should clear deck at '+i);
    for (const i of [109,172]) {
      const [,weight,,y,z] = frames.get(i);
      assert.equal(weight,0);
      assert.ok(Math.abs(y-.105)<.003 && Math.abs(z)<.01,'shoe should rest on deck at '+i);
    }
    console.log(gpu,goofy?'goofy':'regular','brake contact error mm',worst*1000);
  } finally { game.close(); }
}
await run(0);
await run(1);
