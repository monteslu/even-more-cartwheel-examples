// Verify four pavement contacts and the return to the moving board.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { readFileSync } from 'node:fs';
import { launch } from '../deps/cartwheel-engine/tests/agent/channel.mjs';
import { glPin, wgpuPin, scrubDisplay } from '../deps/cartwheel-engine/tools/lib/wgpu-pin.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const run = spawnSync('node', ['deps/cartwheel-engine/tools/with-gpu-suite.mjs','skate-strides','node',process.argv[1]],
    {stdio:'inherit',env:{...process.env,CW_GPU_SUITE_INNER:'1'}});
  process.exit(run.status ?? 1);
}
const gpu = process.env.CW_GPU || 'gl';
const pin = gpu === 'webgpu' ? wgpuPin() : glPin();
const env = {...process.env, ...pin?.env, CW_GPU:gpu, SDL_AUDIODRIVER:'dummy', SDL_VIDEODRIVER:'offscreen',
  CW_START_PAUSED:'1', CW_FRAMES:'99999', SKATE_RUNOUT_AT:'90', SKATE_PLAYERS:'1', SKATE_MODE:'0', SKATE_RUNLOG:'1'};
scrubDisplay(env);
const exe = JSON.parse(readFileSync('build/native/apps/skate_auto.json')).binary;
async function run(goofy) {
  const game = await launch(exe, [], {...env,SKATE_GOOFY:String(goofy),SKATE_SKIN:String(goofy*2)}, {timeoutMs:60000});
  try {
    await game.call('step 150',180000);
    const board = new Map(), shoes = [new Map(),new Map()];
    for (const line of game.output().split('\n')) {
      const [tag,...values] = line.split(' ');
      if (tag === 'run-board') board.set(+values[0],+values[1]);
      if (tag === 'run-shoe') {
        const [tick,foot,...xyz] = values.map(Number);
        shoes[foot].set(tick,xyz);
      }
    }
    for (let i=1; i<54; i++) assert.ok(board.get(i)>board.get(i-1),'board stalled at '+i);
    const side = goofy ? -1 : 1;
    let worst = 0;
    for (const [foot,start,end] of [[0,6,15],[1,15,28],[0,28,39],[1,39,46]]) {
      const [x0,,z0] = shoes[foot].get(start);
      assert.ok(side*z0>.15,'wrong side of deck at '+start);
      for (let i=start; i<=end; i++) {
        const [x,y,z] = shoes[foot].get(i);
        worst = Math.max(worst,Math.hypot(x-x0,y,z-z0));
      }
    }
    assert.ok(worst<.005,'planted foot slid '+worst+' m');
    for (const [foot,tick] of [[0,21],[1,33]]) assert.ok(shoes[foot].get(tick)[1]>.15,'low recovery');
    for (const [foot,tick] of [[0,46],[1,53]]) {
      const [x,y,z] = shoes[foot].get(tick);
      assert.ok(Math.abs(y-.105)<.005 && Math.abs(z)<.12,'missed deck at '+tick);
      assert.ok((x-board.get(tick))*(foot ? -1 : 1)>.12,'wrong truck at '+tick);
    }
    console.log(gpu,goofy?'goofy':'regular','max contact error mm',worst*1000);
  } finally { game.close(); }
}
await run(0);
await run(1);
