// node tests/emberthrone-ascent.mjs [gl|webgpu] [ascent|orchard]
// Treads crossing the bottom of the frame can pass the full-size
// regions and still alternate too quickly beneath the running feet.
// The orchard run turns through sunlight broken up by foreground leaves.
import assert from 'node:assert/strict'
import { mkdirSync, rmSync } from 'node:fs'
import { resolve } from 'node:path'
import { openCart, call } from './lib/romdev.mjs'
import { gate, readFrameDump } from './lib/flash-run.mjs'

const gpu = process.argv[2] ?? 'gl'
assert.ok(['gl', 'webgpu'].includes(gpu))
const route = process.argv[3] ?? 'ascent'
assert.ok(['ascent', 'orchard'].includes(route))
const [start, finish, frames] = route === 'orchard' ? [1, 3, 1080] : [3, 4, 640]
const dir = resolve('out/emberthrone-' + route, gpu)
mkdirSync(dir, { recursive: true })
const path = resolve(dir, 'climb.cwfd')
const h = await openCart('emberthrone_auto', {
  gpu, seed: 1, tag: route,
  load: { preferredSize: { width: 1920, height: 1080 }, firstCommand: 'env ADV_QUALITY=3 ADV_NO_HUD=1' }
})
try {
  try {
    assert.equal(h.gpu, gpu)
    await h.step(240)
    await h.command('from ' + start)
    assert.equal(await h.read('game.route'), start)
    assert.equal(await h.read('cw.quality'), 3)
    assert.equal(await h.read('level.coplanar_baked'), 8)
    await call('frame', { op: 'record', frames, path, downscale: 2, maxSeconds: 400 },
      h.session, { timeoutMs: 450000 })
    assert.equal(await h.read('game.route'), finish)
    for (const key of ['game.deaths', 'bot.stuck', 'view.cam_blocked', 'cw.three.undrawn'])
      assert.equal(await h.read(key), 0, key)
    const ground = await h.command('grounding all')
    assert.equal(ground.world_checked, 1)
    assert.equal(ground.world_bad, 0)
    assert.equal(ground.floating, 0)
  } finally {
    await h.close()
  }
  const run = await readFrameDump(path)
  assert.deepEqual([run.w, run.h, run.frames.length], [960, 540, frames])
  assert.ok(gate(route + ' ' + gpu, run, {}, { fine: 24 }))
} finally {
  rmSync(path, { force: true })
}
