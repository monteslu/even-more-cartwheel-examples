// node tests/emberthrone-pass.mjs [gl|webgpu]
// The meadow lighting briefly took over between the plateau and gorge.
// This was slow enough to pass a flash check but raised mean luma by
// almost 60 levels at frame 660 relative to the brighter endpoint.
import assert from 'node:assert/strict'
import { mkdirSync } from 'node:fs'
import { resolve } from 'node:path'
import { readPng } from './lib/png.mjs'
import { openCart } from './lib/romdev.mjs'

function luma(file) {
  const { w, h, rgb } = readPng(file)
  assert.equal(w, 1920)
  assert.equal(h, 1080)
  let sum = 0
  for (let i = 0; i < rgb.length; i += 3)
    sum += .2126 * rgb[i] + .7152 * rgb[i + 1] + .0722 * rgb[i + 2]
  return sum / (w * h)
}

const gpu = process.argv[2] ?? 'gl'
assert.ok(['gl', 'webgpu'].includes(gpu))
const out = resolve('out/emberthrone-pass', gpu)
mkdirSync(out, { recursive: true })
const h = await openCart('emberthrone_auto', {
  gpu, seed: 1, tag: 'pass',
  load: { preferredSize: { width: 1920, height: 1080 }, firstCommand: 'env ADV_QUALITY=3 ADV_NO_HUD=1' }
})
try {
  await h.step(240)
  await h.command('from 41')
  assert.equal(h.gpu, gpu)
  assert.equal(await h.read('cw.quality'), 3)
  assert.equal(await h.read('game.route'), 41)
  const stops = [360, 500, 660, 820].map(frame => ({ frame, shot: resolve(out, frame + '.png') }))
  await h.looks(820, stops)
  const [start, a, b, end] = stops.map(s => luma(s.shot))
  console.log(gpu, { start, a, b, end })
  assert.ok(Math.max(a, b) < Math.max(start, end) + 25, 'exposure jumps on the pass')
  await h.step(740)
  assert.ok(await h.read('game.route') >= 44, 'missed the far end of the bridge')
  for (const key of ['game.deaths', 'bot.stuck', 'view.cam_blocked', 'cw.three.undrawn'])
    assert.equal(await h.read(key), 0, key)
  const ground = await h.command('grounding all')
  assert.equal(ground.world_checked, 1)
  assert.equal(ground.floating, 0)
  assert.equal(ground.world_bad, 0)
} finally {
  await h.close()
}
