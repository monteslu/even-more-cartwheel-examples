// node tests/emberthrone-sleep.mjs [gl|webgpu]
// Compare a continuous approach and sudden changes of region, including
// the first frames back in a region with previously invisible characters.
import assert from 'node:assert/strict'
import { mkdirSync } from 'node:fs'
import { resolve } from 'node:path'
import { openCart, call } from './lib/romdev.mjs'
import { readPng } from './lib/png.mjs'

const gpu = process.argv[2] ?? 'gl'
assert.ok(['gl', 'webgpu'].includes(gpu))
const dir = resolve('out/emberthrone-sleep', gpu)
mkdirSync(dir, { recursive: true })

async function capture(control) {
  const extra = control ? ' ADV_PROBE_ALL_IK=1' : ''
  const h = await openCart('emberthrone_auto', {
    gpu, seed: 1, tag: 'sleep',
    load: { preferredSize: { width: 1920, height: 1080 }, firstCommand: 'env ADV_QUALITY=3 ADV_NO_HUD=1' + extra }
  })
  const shots = []
  try {
    assert.equal(h.gpu, gpu)
    await h.step(240)
    assert.equal(await h.read('cw.quality'), 3)
    for (const [i, route] of [2, 28, 61, 12, 2].entries()) {
      await h.command('from ' + route)
      const frames = i === 0 ? [1, 5, 60, 160, 270, 400] : [1, 2, 8, 45, 120]
      const looks = frames.map(frame => ({ frame, shot: resolve(dir, `${control}-${i}-${frame}.png`) }))
      await call('frame', { op: 'step', frames: frames.at(-1), looks }, h.session, { timeoutMs: 180000 })
      shots.push(...looks.map(l => l.shot))
      const sleeping = await h.read('view.sleeping')
      console.log(gpu, { control, route, sleeping })
      if (control) assert.equal(sleeping, 0)
      else assert.ok(sleeping > 0)
      assert.equal(await h.read('cw.three.undrawn'), 0)
      assert.equal(await h.read('bot.stuck'), 0)
    }
  } finally {
    await h.close()
  }
  return shots
}

const all = await capture(true), visible = await capture(false)
assert.notDeepEqual(readPng(all[0]).rgb, readPng(all[3]).rgb, 'camera did not move')
for (const [i, file] of visible.entries()) {
  const a = readPng(all[i]), b = readPng(file)
  assert.deepEqual([a.w, a.h, b.w, b.h], [1920, 1080, 1920, 1080])
  assert.ok(Buffer.from(a.rgb).equals(Buffer.from(b.rgb)), file)
}
console.log(gpu, visible.length, 'frames match')
