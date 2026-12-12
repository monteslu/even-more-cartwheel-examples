// node tests/emberthrone-gate-road.mjs [gl|webgpu]
// The white paving behind the grille competed with the fighters. At
// frame 260 nearly 30% of the lower middle of the screen exceeded 90%
// luma. Check both ends of the range so a dark frame cannot pass.
import assert from 'node:assert/strict'
import { mkdirSync } from 'node:fs'
import { resolve } from 'node:path'
import { readPng } from './lib/png.mjs'
import { openCart } from './lib/romdev.mjs'

function road(file) {
  const { w, h, rgb } = readPng(file)
  assert.equal(w, 1920)
  assert.equal(h, 1080)
  let sum = 0, bright = 0
  for (let y = 600; y < 970; y++) {
    for (let x = 460; x < 1460; x++) {
      const i = (y*w + x)*3
      const luma = .2126*rgb[i] + .7152*rgb[i+1] + .0722*rgb[i+2]
      sum += luma
      if (luma > .9*255) bright++
    }
  }
  return { mean: sum/370000, bright: bright/370000 }
}

const gpu = process.argv[2] ?? 'gl'
assert.ok(['gl', 'webgpu'].includes(gpu))
const out = resolve('out/emberthrone-gate-road', gpu)
mkdirSync(out, { recursive: true })
const h = await openCart('emberthrone_auto', {
  gpu, seed: 1, tag: 'gate-road',
  load: { preferredSize: { width: 1920, height: 1080 }, firstCommand: 'env ADV_QUALITY=3 ADV_NO_HUD=1' }
})
try {
  await h.step(240)
  await h.command('from 177')
  assert.equal(h.gpu, gpu)
  assert.equal(await h.read('cw.quality'), 3)
  assert.equal(await h.read('game.route'), 177)
  const stops = [185, 260, 340, 425].map(frame => ({ frame, shot: resolve(out, frame + '.png') }))
  await h.looks(640, stops)
  for (const { frame, shot } of stops) {
    const { mean, bright } = road(shot)
    console.log(gpu, frame, { mean, bright })
    assert.ok(mean > 75, 'lost the detail in the paving')
    assert.ok(bright < .12, 'glare across the gate road')
  }
  assert.ok(await h.read('game.route') >= 178, 'never reached the courtyard')
  const ground = await h.command('grounding all')
  assert.ok(ground.shown > 0, 'no visible trees checked')
  assert.equal(ground.floating, 0, 'tree above drawn terrain')
  assert.equal(ground.world_checked, 1)
  assert.equal(ground.world_bad, 0)
  for (const key of ['game.deaths', 'bot.stuck', 'view.cam_blocked', 'cw.three.undrawn'])
    assert.equal(await h.read(key), 0, key)
} finally {
  await h.close()
}

// Raise only the exposure, keeping the same camera, time and input.
const control = await openCart('emberthrone_auto', {
  gpu, seed: 1, tag: 'gate-road-control',
  load: { preferredSize: { width: 1920, height: 1080 }, firstCommand: 'env ADV_QUALITY=3 ADV_NO_HUD=1 ADV_PROBE_EXPOK=3' }
})
try {
  await control.step(240)
  await control.command('from 177')
  const shot = resolve(out, 'glare.png')
  await control.looks(260, [{ frame: 260, shot }])
  const { bright } = road(shot)
  console.log(gpu, 'overexposed control', { bright })
  assert.ok(bright >= .12, 'missed the overexposed road')
} finally {
  await control.close()
}
