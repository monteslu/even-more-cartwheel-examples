import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { readFileSync } from 'node:fs';
import { launch } from '../deps/cartwheel-engine/tests/agent/channel.mjs';
import { glPin, wgpuPin, scrubDisplay } from '../deps/cartwheel-engine/tools/lib/wgpu-pin.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const run = spawnSync('node', ['deps/cartwheel-engine/tools/with-gpu-suite.mjs','skate-rails','node',process.argv[1]],
    {stdio:'inherit',env:{...process.env,CW_GPU_SUITE_INNER:'1'}});
  process.exit(run.status ?? 1);
}
// Sunnyside flat bar, along +X. Measure the actual board transform at
// the lowest edge of the casting or the maple between the trucks.
const gpu = process.env.CW_GPU || 'gl';
const pin = gpu === 'webgpu' ? wgpuPin() : glPin();
const exe = JSON.parse(readFileSync('build/native/apps/skate_auto.json')).binary;
for (const kind of [3,0,1,2,'rock']) {
  const rock = kind === 'rock';
  const env = {...process.env, ...pin?.env, CW_GPU:gpu, SDL_AUDIODRIVER:'dummy', SDL_VIDEODRIVER:'offscreen',
    CW_START_PAUSED:'1', CW_FRAMES:'99999', SKATE_LINE:'6', SKATE_PLAYERS:'1', SKATE_MODE:'0',
    SKATE_GRIND_DIR:String(rock ? 0 : kind), ...(rock ? {SKATE_ROCK:'1'} : {}), SKATE_GRINDLOG:'1'};
  scrubDisplay(env);
  const game = await launch(exe, [], env, {timeoutMs:60000});
  try {
    await game.call('step 360',180000);
    const frames = new Map();
    for (const row of game.output().split('\n').filter(l=>l.startsWith('rail-pose '))) {
      const [,k,age,...pose] = row.split(' ').slice(1).map(Number);
      if (age>=0) assert.equal(k,rock ? age<=12 ? 0 : age<=32 ? 1 : 2 : kind);
      frames.set(age,pose);
    }
    const contact = [...frames.keys()].filter(i=>i>=7);
    assert.ok(contact.length>50, 'short grind '+kind+' '+frames.size);
    let peak = 0;
    for (const [age,[y,z,w,foot,,hx,forward,sparks]] of frames) {
      assert.equal(sparks,Number(kind!==3 && age>=7),'sparks at '+age);
      if (age<0) continue;
      const gap = kind===3 ? y+.094 : y+.0187*(1-2*z*z)-.2193*Math.abs(2*z*w);
      assert.ok(gap>-.001 && foot<.005,'penetration or lost shoe at '+age);
      if (age<7) continue;
      peak = Math.max(peak,Math.abs(gap));
      assert.ok(Math.abs(gap)<.001,'rail clearance '+gap);
      if (kind===3) assert.ok(Math.abs(forward)<.005);
      if (age>=24 && (kind===1 || kind===2)) {
        const side = kind===1 ? 1 : -1;
        assert.ok(hx*side>.09 && z*side<-.09,'wrong truck loaded');
      }
    }
    assert.ok(frames.get(10)[4]<frames.get(35)[4]-.04,'no knee bend');
    if (rock) {
      for (let i=13;i<=44;i++) assert.ok(Math.abs(frames.get(i)[1]-frames.get(i-1)[1])<.034,'snapped at '+i);
      assert.ok(frames.get(24)[1]<-.09 && frames.get(44)[1]>.09,'missing truck change');
      assert.ok(frames.get(32)[5]>.09 && frames.get(51)[5]<-.09,'hips did not follow');
    }
    const last = frames.get(contact.at(-1));
    assert.ok(frames.has(-8),'missing pop off bar');
    assert.ok(Math.abs(last[0]-frames.get(-1)[0])<.002,'board jumped on release');
    if (kind===3) {
      assert.ok(frames.get(0)[6]>.9 && frames.get(-8)[6]>.9);
      for (const start of [0,-1]) for (let j=1;j<=7;j++) {
        const age = start===0 ? j : -1-j;
        assert.ok(Math.abs(frames.get(age)[6]-frames.get(age+(start===0?-1:1))[6])<.4,'snapped on turn '+age);
      }
    }
    console.log(gpu,kind,contact.length,'loaded ticks, max clearance mm',(1000*peak).toFixed(3));
  } finally { game.close(); }
}
