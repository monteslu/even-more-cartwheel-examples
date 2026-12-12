// node tests/emberthrone-wood.mjs [gl|webgpu]
// Start with an unopened chest. The camera used to cross the keeper's
// head about 1,380 frames into the return, even with cam_blocked at zero.
import assert from 'node:assert/strict'
import { openCart, call } from './lib/romdev.mjs'

const gpu = process.argv[2] ?? 'gl'
assert.ok(['gl', 'webgpu'].includes(gpu))
const h = await openCart('emberthrone_auto', {
  gpu, seed: 1, tag: 'wood',
  load: { preferredSize: { width: 1920, height: 1080 }, firstCommand: 'env ADV_QUALITY=3 ADV_NO_HUD=1' }
})
try {
  await h.step(240)
  assert.equal(h.gpu, gpu)
  assert.equal(await h.read('cw.quality'), 3)
  for (const route of [29, 30]) {
    await h.command('from ' + route)
    assert.equal(await h.read('game.route'), route)
    const flag = 1 << 11
    const before = await h.read('game.charms')
    assert.equal((await h.read('game.flags0')) & flag, route === 29 ? 0 : flag)
    const result = await call('frame', { op: 'flash', frames: 1940, maxSeconds: 450 },
                              h.session, { timeoutMs: 500000 })
    console.log(gpu, route, before, await h.read('game.charms'), result.summary, result.problems)
    assert.ok(result.control?.failsAsItMust, 'injected strobe was missed')
    assert.ok(result.pass, result.problems.join('\n'))
    assert.equal((await h.read('game.flags0')) & flag, flag)
    assert.equal(await h.read('game.charms'), before + (route === 29 ? 1 : 0))
    for (const key of ['game.deaths', 'bot.stuck', 'view.cam_blocked'])
      assert.equal(await h.read(key), 0, key)
  }
} finally {
  await h.close()
}
