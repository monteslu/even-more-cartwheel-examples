// Exercise both supporting trucks, both returns to four wheels and a
// nose manual that transitions directly into a charged ollie.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { readFileSync, writeFileSync, mkdirSync } from 'node:fs';
import { resolve } from 'node:path';
import { launch } from '../deps/cartwheel-engine/tests/agent/channel.mjs';
import { glPin, wgpuPin, scrubDisplay } from '../deps/cartwheel-engine/tools/lib/wgpu-pin.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const run = spawnSync('node', ['deps/cartwheel-engine/tools/with-gpu-suite.mjs','skate-manuals','node',process.argv[1]],
    {stdio:'inherit',env:{...process.env,CW_GPU_SUITE_INNER:'1'}});
  process.exit(run.status ?? 1);
}
const pad = resolve('out/skate-manuals.txt');
mkdirSync('out', {recursive:true});
writeFileSync(pad, `0 0 0 -
10 0 1 -
90 0 0 -
110 0 0 m
111 0 0 -
152 0 0 m
153 0 0 -
175 0 -1 m
176 0 0 -
210 0 0 m
211 0 0 -
225 0 -1 m
226 0 0 -
250 0 0 o
269 0 0 -
`);
const gpu = process.env.CW_GPU || 'gl';
const pin = gpu === 'webgpu' ? wgpuPin() : glPin();
const env = {...process.env, ...pin?.env, CW_GPU:gpu, SDL_AUDIODRIVER:'dummy', SDL_VIDEODRIVER:'offscreen',
  CW_START_PAUSED:'1', CW_FRAMES:'99999', SKATE_PAD:pad, SKATE_PLAYERS:'1', SKATE_MODE:'0', SKATE_MANUALLOG:'1'};
scrubDisplay(env);
const exe = JSON.parse(readFileSync('build/native/apps/skate_auto.json')).binary;
const game = await launch(exe, [], env, {timeoutMs:60000});
try {
  await game.call('step 114',180000);
  await game.screenshot('world',1);
  await game.screenshot('world',1);
  await game.call('step 171',180000);
  const rows = game.output().split('\n').filter(l=>l.startsWith('manual-pose ')).map(l=>l.split(' ').slice(1).map(Number));
  const held = rows.filter(r=>Math.round(r[0]*60)===114);
  assert.ok(held.length>=2,'missing repeat draw');
  for (const row of held) assert.deepEqual(row,held[0],'pose advanced while paused');
  // t is the simulation clock in seconds. The game reads the pad before incrementing it.
  const frames = new Map(rows.map(([t,...pose]) => [Math.round(t*60)-1,pose]));
  for (const [start,end,side] of [[110,152,1],[175,210,-1],[225,250,-1]]) {
    const free = side===1 ? 1 : 2, pivot = 3-free;
    const pop = end===250;
    let maxStep = 0;
    for (let i=start; i<end+(pop?19:8); i++) {
      const p = frames.get(i);
      assert.equal(p[0], i<end || pop ? side : 0, 'manual state at '+i);
      assert.ok(Math.abs(p[pivot])<.001, 'support wheel drift at '+i);
      assert.ok(p[5]<.005, 'foot missed deck at '+i);
      const delta = p[free]-frames.get(i-1)[free];
      maxStep = Math.max(maxStep, Math.abs(delta));
      if (i<start+10) assert.ok(delta>=-.001, 'lift reversed at '+i);
      if (i>=end) assert.ok(delta<=.001, 'release reversed at '+i);
    }
    assert.ok(maxStep<.022, 'axle jumped '+maxStep);
    assert.ok(frames.get(start+2)[3]*side<-.04, 'hips should lead the lift');
    assert.ok(frames.get(start+5)[4]<frames.get(start-1)[4]-.024, 'knees should load');
    assert.ok(frames.get(start+12)[free]>.07, 'missing lift');
    assert.ok(frames.get(end+(pop?18:7))[free]<.001, 'wheels did not settle');
    console.log(gpu,side===1?'manual':'nose manual',pop?'to ollie':'to roll','peak axle step mm',(1000*maxStep).toFixed(1));
  }
  const status = await game.call('fields skater.state skater.bails');
  const fields = status.fields || status;
  assert.equal(fields['skater.state'][0],1,'expected air after ollie');
  assert.equal(fields['skater.bails'][0],0);
} finally { game.close(); }
