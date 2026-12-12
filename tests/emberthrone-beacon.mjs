// node tests/emberthrone-beacon.mjs [gl|webgpu]
// Low pine branches cut across bright snow as the camera turns towards
// the chest around frame 540. A clear ray to the hero misses the needles.
import assert from 'node:assert/strict'
import { openCart, call } from './lib/romdev.mjs'

const gpu = process.argv[2] ?? 'gl'
assert.ok(['gl','webgpu'].includes(gpu))
const h = await openCart('emberthrone_auto', {
  gpu, seed: 1, tag: 'beacon',
  load: { preferredSize: { width: 1920, height: 1080 }, firstCommand: 'env ADV_QUALITY=3 ADV_NO_HUD=1' }
})
try {
  await h.step(240)
  await h.command('from 39')
  assert.equal(h.gpu, gpu)
  assert.equal(await h.read('cw.quality'), 3)
  assert.equal(await h.read('game.route'), 39)
  assert.equal((await h.read('game.flags0')) & (1 << 10), 0)
  const hearts = await h.read('game.hearts')
  const result = await call('frame', { op: 'flash', frames: 1250, maxSeconds: 400 },
                            h.session, { timeoutMs: 450000 })
  console.log(gpu, result.summary, result.problems, result.control)
  assert.ok(result.control?.failsAsItMust, 'injected strobe was missed')
  assert.ok(result.pass, result.problems.join('\n'))
  assert.ok((await h.read('game.flags0')) & (1 << 10), 'missed the chest')
  assert.equal(await h.read('game.hearts'), hearts + 1)
  for (const key of ['game.deaths', 'bot.stuck', 'view.cam_blocked'])
    assert.equal(await h.read(key), 0, key)
  // Stay with the player through the return duel. A boulder used to
  // trap the player at the cliff turn near frame 2380.
  await h.step(1850)
  assert.ok(await h.read('game.route') >= 41, 'missed the cliff road')
  for (const key of ['game.deaths', 'bot.stuck', 'view.cam_blocked', 'cw.three.undrawn'])
    assert.equal(await h.read(key), 0, key)
  assert.equal(await h.read('level.coplanar_baked'), 8)
  const ground = await h.command('grounding all')
  assert.equal(ground.world_checked, 1)
  assert.equal(ground.floating, 0)
  assert.equal(ground.world_bad, 0)
} finally {
  await h.close()
}
