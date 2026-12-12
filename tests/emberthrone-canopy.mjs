// node tests/emberthrone-canopy.mjs [gl|webgpu]
// Cross the crown LOD bands and return to a previously hidden forest.
// Test on the first rendered frame after each jump, before wind can mask
// a stale terrain offset. A run with terrain following off must fail.
import assert from 'node:assert/strict'
import { openCart } from './lib/romdev.mjs'

const gpu = process.argv[2] ?? 'gl'
assert.ok(['webgpu', 'gl'].includes(gpu))
for (const control of [false, true]) {
  const extra = control ? ' ADV_PROBE_TREES_NOFOLLOW=1' : ''
  const h = await openCart('emberthrone_auto', {
    gpu, seed: 1, tag: 'canopy', load: { firstCommand: 'env ADV_QUALITY=3' + extra }
  })
  try {
    await h.step(240)
    await h.command('from 1')
    assert.equal(h.gpu, gpu)
    assert.equal(await h.read('cw.quality'), 3)
    let floating = 0, shown = 0, worst = 0
    for (const [x,z] of [[160,252],[160,192],[160,139],[256,175],[448,320],
                         [256,175],[160,139],[160,192],[160,252]]) {
      const cam = await h.command(`groundcam ${x} ${z} 3 -18 0`)
      assert.equal(cam.groundcam, 1)
      const g = await h.command('grounding')
      assert.ok(g.shown > 0, `no trees at ${x},${z}`)
      floating += g.floating
      shown += g.shown
      worst = Math.max(worst, g.tree_gap)
      if (!control) assert.equal(g.floating, 0, `floating trees at ${x},${z} (gap ${g.tree_gap})`)
    }
    console.log(gpu, { control, shown, floating, worst })
    if (control) assert.ok(floating > 0, 'unseated tree control was missed')
  } finally {
    await h.close()
  }
}
