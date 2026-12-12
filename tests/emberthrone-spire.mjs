// node tests/emberthrone-spire.mjs [gl|webgpu]
// Follow the actual spiral from the Windward shrine. A jump straight to the
// return sets progress flags and cannot establish that the roof is reachable.
import assert from 'node:assert/strict'
import { openCart } from './lib/romdev.mjs'

const gpu = process.argv[2] ?? 'gl'
assert.ok(['gl', 'webgpu'].includes(gpu))
const h = await openCart('emberthrone_auto', {
  gpu, seed: 1, tag: 'spire', load: { firstCommand: 'env ADV_QUALITY=3' }
})
const chest = 1 << 12
async function sample() {
  const y = await h.read('player.y')
  return {
    route: await h.read('game.route'), cm: y[0],
    hearts: await h.read('game.hearts'), opened: !!((await h.read('game.flags0')) & chest)
  }
}
try {
  await h.step(240)
  await h.command('from 61')
  const start = await sample()
  assert.equal(start.route, 61)
  assert.equal(start.opened, false)
  assert.equal(await h.read('cw.quality'), 3)
  const earned = s => s.opened && s.hearts === start.hearts + 1
  let s = start, roof = null
  // Sample more closely on the last flight so the reward must appear
  // on the summit itself, thirty metres above the surrounding court.
  for (let frame = 0; frame < 6000 && s.route < 170;) {
    const n = s.route >= 108 && s.route <= 119 ? 30 : 240
    await h.step(n)
    frame += n
    s = await sample()
    if (!roof && earned(s)) {
      assert.ok(s.cm >= 4500, 'heart collected below the summit')
      roof = s
    }
  }
  console.log(gpu, { start, roof, finish: s })
  assert.ok(roof, 'missing summit pickup')
  assert.ok(s.route >= 170 && s.cm < 2000, 'did not descend to the court')
  assert.ok(earned(s))
  for (const key of ['bot.stuck', 'game.deaths', 'view.cam_blocked'])
    assert.equal(await h.read(key), 0, key)
  // Negative controls for a flag without the reward, and a different heart.
  assert.equal(earned({ ...roof, hearts: start.hearts }), false)
  assert.equal(earned({ ...roof, opened: false }), false)
} finally {
  await h.close()
}
