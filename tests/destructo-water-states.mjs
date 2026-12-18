// Check the reservoir and the spill in both cameras, including the animated flood surface.
import { openCart } from './lib/romdev.mjs';
import assert from 'node:assert/strict';
import { mkdirSync } from 'node:fs';

const dir = 'out/gate/destructo-spill';
mkdirSync(dir, { recursive:true });
for (const gpu of ['gl', 'webgpu']) {
  const h = await openCart('destructo_auto', { gpu, tag:'destructo-spill' });
  try {
    const opts = { LEVEL_NAME:'Hoover Dam', NO_HUD:1, QUALITY:3, SCENE:'dam' };
    for (const [k,v] of Object.entries(opts)) await h.command(`dm set ${k} "${v}"`);
    for (const camera of ['wide','collapse']) {
      if (camera === 'collapse') await h.command('dm set SCENE_CAM "1"');
      await h.command('dm restart');
      for (const frames of [260,20,20]) {
        await h.step(frames);
        const s = await h.state();
        console.log(gpu, camera, h.frame, s['game.broken'], s['cw.three.missing'], s['cw.three.undrawn']);
        await h.shot(`${dir}/${gpu}-${camera}-${h.frame}.png`);
        assert.equal(s['cw.three.missing'], 0, s['cw.three.missing_states']);
        assert.equal(s['cw.three.undrawn'], 0);
        assert.ok(s['game.broken'] > 0);
      }
    }
  } finally { await h.close(); }
}
