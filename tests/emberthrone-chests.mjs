// node tests/emberthrone-chests.mjs [gl|webgpu]
// Enter each route before the interaction. Jumping past it grants
// progress without checking that the player can open the chest.
import assert from 'node:assert/strict'
import { openCart } from './lib/romdev.mjs'

const gpu = process.argv[2] ?? 'gl'
assert.ok(['gl', 'webgpu'].includes(gpu))
const h = await openCart('emberthrone_auto', {
  gpu, seed: 1, tag: 'chests', load: { firstCommand: 'env ADV_QUALITY=3' }
})
try {
  await h.step(240)
  assert.equal(await h.read('level.coplanar_baked'), 8)
  // Enter at the shrine. A jump onto the upper spiral starts below the roof.
  for (const [route, flag, item] of [[8,3,'maul'], [29,11,'charms'], [39,10,'hearts'], [61,12,'hearts']]) {
    await h.command('from ' + route)
    const reward = 'game.' + item
    const before = await h.read(reward)
    assert.equal(await h.read('game.route'), route)
    assert.equal((await h.read('game.flags0')) & (1 << flag), 0)
    const fields = ['game.route', 'game.flags0', reward, 'game.deaths', 'bot.stuck', 'view.cam_blocked']
    let frames = 0, state
    while (frames < 5400) {
      const [look] = await h.looks(300, [{ frame: 300, fields }])
      state = look.fields
      frames += 300
      if (state['game.flags0'] & (1 << flag)) break
    }
    console.log(gpu, route, frames, before, state)
    assert.ok(state['game.flags0'] & (1 << flag), 'missing chest flag ' + flag)
    assert.equal(state[reward], before + 1, reward)
    for (const key of ['game.deaths', 'bot.stuck', 'view.cam_blocked'])
      assert.equal(state[key], 0, key)
  }
} finally {
  await h.close()
}
