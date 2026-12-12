// node tests/emberthrone-arcade.mjs [gl|webgpu]
// A clear ray to the head can still leave the body hidden by the coping.
// Track the lens during the first roll across the royal road.
import assert from 'node:assert/strict'
import { call, openCart } from './lib/romdev.mjs'

const gpu = process.argv[2] ?? 'gl'
const h = await openCart('emberthrone_auto', {
  gpu, seed: 1, tag: 'arcade', load: { firstCommand: 'env ADV_QUALITY=3 ADV_NO_HUD=1' }
})
try {
  await h.step(240)
  await h.command('from 180')
  assert.equal(h.gpu, gpu)
  assert.equal(await h.read('game.route'), 180)
  await h.step(930)
  const script = `(() => {
    const points = []
    return (f, h, t) => {
      points.push(f['cam.pos'].map(Number))
      return t.frame === 219 ? {stop:true, result:points} : {}
    }
  })()`
  const {result} = await call('input', {
    op: 'policy', script, fields: ['cam.pos'], every: 1, delay: 1, maxFrames: 220
  }, h.session, {timeoutMs: 180000})
  assert.equal(result.length, 220)
  const offsets = result.map(([x,,z]) => Math.abs(x - 58 - (z-125)*5/67))
  const furthest = Math.max(...offsets)
  const step = Math.max(...result.slice(1).map((p,i) => Math.hypot(...p.map((v,k) => v-result[i][k]))))
  console.log(gpu, {furthest, step})
  assert.ok(furthest > 3, 'the camera never swung towards the parapet')
  assert.ok(furthest < 4.85, 'the camera passed the inner edge of the parapet')
  assert.ok(step < 1, 'the camera jumped during the locked duel')
  for (const k of ['bot.stuck', 'view.cam_blocked', 'game.deaths']) assert.equal(await h.read(k), 0, k)
} finally {
  await h.close()
}
