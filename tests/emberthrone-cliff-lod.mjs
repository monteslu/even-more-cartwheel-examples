// node tests/emberthrone-cliff-lod.mjs [gl|webgpu]
// Cross the wood, visit the heights and meadow, then return to the wood.
// Keep the camera path and draw count fixed while changing the rock indices.
import assert from 'node:assert/strict'
import { mkdirSync } from 'node:fs'
import { resolve } from 'node:path'
import { openCart, call } from './lib/romdev.mjs'
import { readPng } from './lib/png.mjs'

const gpu = process.argv[2] ?? 'gl'
assert.ok(['gl','webgpu'].includes(gpu))
const dir = resolve('out/emberthrone-cliff-lod', gpu)
mkdirSync(dir, { recursive: true })

async function capture(full) {
  const extra = full ? ' ADV_PROBE_FULLCLIFFS=1' : ''
  const h = await openCart('emberthrone_auto', {
    gpu, seed: 1, tag: 'cliff-lod',
    load: { preferredSize: { width: 1920, height: 1080 }, firstCommand: 'env ADV_QUALITY=3 ADV_NO_HUD=1' + extra }
  })
  const samples = []
  try {
    assert.equal(h.gpu, gpu)
    await h.step(240)
    assert.equal(await h.read('cw.quality'), 3)
    for (const route of [28, 41, 1, 28]) {
      await h.command('from ' + route)
      const looks = [45, 155, 260].map(frame => ({ frame, shot: resolve(dir, `${full}-${samples.length}-${frame}.png`) }))
      await call('frame', { op: 'step', frames: looks.at(-1).frame, looks }, h.session, { timeoutMs: 180000 })
      const { triangles, draw_calls } = await h.command('perf')
      console.log(gpu, full, route, triangles, draw_calls)
      assert.ok(triangles > 0 && draw_calls > 0)
      for (const key of ['cw.three.undrawn', 'bot.stuck', 'game.deaths', 'view.cam_blocked'])
        assert.equal(await h.read(key), 0, key)
      samples.push({ route, triangles, draw_calls, looks })
    }
  } finally { await h.close() }
  return samples
}

const control = await capture(true), tiled = await capture(false)
for (const [i, sample] of tiled.entries()) {
  const ref = control[i]
  assert.equal(sample.draw_calls, ref.draw_calls)
  assert.ok(sample.triangles <= ref.triangles)
  if (sample.route === 28) assert.ok(sample.triangles < ref.triangles * .85)
  for (const [j, { frame, shot }] of sample.looks.entries()) {
    const a = readPng(ref.looks[j].shot), b = readPng(shot)
    assert.deepEqual([a.w, a.h, b.w, b.h], [1920, 1080, 1920, 1080])
    let changed = 0
    for (let k = 0; k < a.rgb.length; k += 3)
      if (Math.abs(a.rgb[k]-b.rgb[k]) > 12 || Math.abs(a.rgb[k+1]-b.rgb[k+1]) > 12 ||
          Math.abs(a.rgb[k+2]-b.rgb[k+2]) > 12) changed++
    console.log(gpu, sample.route, frame, changed)
    assert.ok(changed < a.w * a.h * .01, shot)
  }
}
