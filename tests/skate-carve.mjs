// Reverse the turn on flat ground. A rigid control must lift the outside wheels.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { readFileSync } from 'node:fs';
import { resolve } from 'node:path';
import { launch } from '../deps/cartwheel-engine/tests/agent/channel.mjs';
import { glPin, wgpuPin, scrubDisplay } from '../deps/cartwheel-engine/tools/lib/wgpu-pin.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const run = spawnSync('node', ['deps/cartwheel-engine/tools/with-gpu-suite.mjs','skate-carve','node',process.argv[1]],
    {stdio:'inherit',env:{...process.env,CW_GPU_SUITE_INNER:'1'}});
  process.exit(run.status ?? 1);
}
const pad = resolve('games/skate/tools/pads/carve.txt');
const exe = JSON.parse(readFileSync('build/native/apps/skate_auto.json')).binary;
const gpu = process.env.CW_GPU || 'gl';
const pin = gpu === 'webgpu' ? wgpuPin() : glPin();
async function run(goofy,control) {
  const env = {...process.env,...pin?.env,CW_GPU:gpu,SDL_AUDIODRIVER:'dummy',SDL_VIDEODRIVER:'offscreen',
    CW_START_PAUSED:'1',CW_FRAMES:'99999',SKATE_PAD:pad,SKATE_PLAYERS:'1',SKATE_MODE:'0',
    SKATE_CARVELOG:'1',SKATE_GOOFY:String(goofy)};
  if (control) env.SKATE_BOARD_CONTROL = '1';
  else delete env.SKATE_BOARD_CONTROL;
  scrubDisplay(env);
  const game = await launch(exe,[],env,{timeoutMs:60000});
  try {
    await game.call('step 220',180000);
    const rows = game.output().split('\n').filter(l=>l.startsWith('carve-pose '))
      .map(l=>l.split(' ').slice(1).map(Number)).filter(([tick])=>tick>=100 && tick<=200);
    assert.equal(new Set(rows.map(r=>r[0])).size,101);
    const roll = rows.map(r=>r[1]);
    assert.ok(Math.min(...roll)<-.07 && Math.max(...roll)>.07,'missed a turn');
    const worst = Math.max(...rows.map(r=>r[4]));
    console.log(gpu,control?'rigid control':goofy?'goofy':'regular','worst contact error mm',1000*worst);
    if (control) {
      assert.ok(worst>.012,'rigid control never lost contact');
      return;
    }
    assert.ok(worst<.001,'wheel left the surface');
    for (const [tick,tilt,rear,front,,foot] of rows) {
      assert.ok(foot<.005,'shoe detached at '+tick);
      assert.ok(Math.abs(rear+front)<.001,'axles out of phase at '+tick);
      if (Math.abs(tilt)>.04)
        assert.ok(front*tilt<-.001 && Math.abs(front)<.2,'wrong steering at '+tick);
    }
  } finally { game.close(); }
}
await run(0,false);
await run(1,false);
await run(0,true);
