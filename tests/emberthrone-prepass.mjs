// node tests/emberthrone-prepass.mjs [gl|webgpu]
// The inline depth pass must retain the separate pass's picture, including
// foliage cutouts, camera motion and the keep's animated figures.
import assert from 'node:assert/strict'
import { createHash } from 'node:crypto'
import { mkdirSync, readFileSync } from 'node:fs'
import { resolve } from 'node:path'
import { openCart } from './lib/romdev.mjs'

const gpu = process.argv[2] ?? 'gl'
const dir = resolve('out/emberthrone-prepass', gpu)
mkdirSync(dir, {recursive: true})
const reference = new Map()
for (const separate of [true, false]) {
  const h = await openCart('emberthrone_auto', {
    gpu, seed: 1, tag: 'depth', load: {
      preferredSize: {width: 1920, height: 1080}, firstCommand: 'env ADV_QUALITY=3 ADV_NO_HUD=1'
    }
  })
  try {
    assert.equal(h.gpu, gpu)
    await h.step(240)
    // Each command consumes one frame. Leave the shipping path untouched.
    if (separate !== (gpu === 'gl')) await h.command('set World/Post depth_prepass_layers ' + (separate ? 0 : 1))
    else await h.step(1)
    for (const route of [30, 1, 20, 39, 183]) {
      await h.command('from ' + route)
      const shots = [110, 186].map(frame => ({
        frame, shot: resolve(dir, [route, frame, separate ? 'reference' : 'inline'].join('-') + '.png')
      }))
      await h.looks(186, shots)
      const pipeline = await h.command('pipeline')
      assert.equal(pipeline.passes.find(p => p.name === 'depth_prepass')?.ran, separate)
      assert.equal(await h.read('cw.three.undrawn'), 0)
      for (const {frame, shot} of shots) {
        const key = route + '/' + frame
        const hash = createHash('sha256').update(readFileSync(shot)).digest('hex')
        if (separate) reference.set(key, hash)
        else assert.equal(hash, reference.get(key), gpu + ' changed at route/frame ' + key)
      }
    }
  } finally { await h.close() }
}
console.log(gpu, reference.size, 'identical frames')
