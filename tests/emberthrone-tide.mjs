// node tests/emberthrone-tide.mjs [webgpu|gl]
// A one-frame stripe every 16 frames in the WebGPU fog is easy to miss
// in screenshots. Cover the lock, first phase change and return to combat.
import assert from 'node:assert/strict'
import { openCart, call } from './lib/romdev.mjs'

const gpu = process.argv[2] ?? 'webgpu'
assert.ok(['webgpu', 'gl'].includes(gpu))
const h = await openCart('emberthrone_auto', {
  gpu, seed: 1, tag: 'tide', load: { firstCommand: 'env ADV_QUALITY=3' }
})
try {
  await h.step(240)
  await h.command('from 22')
  assert.equal(h.gpu, gpu)
  assert.equal(await h.read('game.route'), 22)
  assert.equal(await h.read('cw.quality'), 3)
  assert.equal(await h.read('level.coplanar_baked'), 8)
  const reactions = await h.read('tale.reacts')
  const f = await call('frame', { op: 'flash', frames: 720, maxSeconds: 500 },
                       h.session, { timeoutMs: 550000 })
  console.log(gpu, f.summary, f.problems, f.control)
  assert.ok(f.control?.failsAsItMust, 'injected strobe was missed')
  assert.ok(f.pass, f.problems.join('\n'))
  assert.ok(await h.read('tale.reacts') > reactions, 'the boss did not change phase')
  for (const key of ['view.cam_blocked', 'bot.stuck', 'game.deaths'])
    assert.equal(await h.read(key), 0, key)
  const ground = await h.command('grounding all')
  console.log(gpu, ground)
  assert.equal(ground.world_checked, 1)
  assert.equal(ground.floating, 0)
  assert.equal(ground.world_bad, 0)
} finally {
  await h.close()
}
