// node tests/emberthrone-ascent.mjs [gl|webgpu]
// Treads crossing the bottom of the frame can pass the full-size
// regions and still alternate too quickly beneath the running feet.
import assert from 'node:assert/strict'
import { mkdirSync, rmSync } from 'node:fs'
import { resolve } from 'node:path'
import { openCart, call } from './lib/romdev.mjs'
import { gate, readFrameDump } from './lib/flash-run.mjs'

const gpu = process.argv[2] ?? 'gl'
assert.ok(['gl', 'webgpu'].includes(gpu))
const dir = resolve('out/emberthrone-ascent', gpu)
mkdirSync(dir, { recursive: true })
const path = resolve(dir, 'climb.cwfd')
const h = await openCart('emberthrone_auto', {
  gpu, seed: 1, tag: 'ascent',
  load: { preferredSize: { width: 1920, height: 1080 }, firstCommand: 'env ADV_QUALITY=3 ADV_NO_HUD=1' }
})
try {
  try {
    assert.equal(h.gpu, gpu)
    await h.step(240)
    await h.command('from 3')
    assert.equal(await h.read('game.route'), 3)
    assert.equal(await h.read('cw.quality'), 3)
    assert.equal(await h.read('level.coplanar_baked'), 8)
    await call('frame', { op: 'record', frames: 640, path, downscale: 2, maxSeconds: 400 },
      h.session, { timeoutMs: 450000 })
    assert.equal(await h.read('game.route'), 4)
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
  assert.deepEqual([run.w, run.h, run.frames.length], [960, 540, 640])
  assert.ok(gate('ascent ' + gpu, run, {}, { fine: 24 }))
} finally {
  rmSync(path, { force: true })
}
