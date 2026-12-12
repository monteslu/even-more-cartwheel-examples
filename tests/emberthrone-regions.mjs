// node tests/emberthrone-regions.mjs [gl|webgpu]
// Cart counterpart to games/emberthrone/tools/capture-look.sh. Keep one
// session warm so region changes also exercise the lighting transitions.
import assert from 'node:assert/strict'
import { mkdirSync, rmSync, readFileSync } from 'node:fs'
import { resolve } from 'node:path'
import { execFileSync } from 'node:child_process'
import { openCart } from './lib/romdev.mjs'

const gpu = process.argv[2] ?? 'gl'
assert.ok(['gl', 'webgpu'].includes(gpu))
// Start and end route points. The heights advance on the command frame.
const routes = {
  meadow: [1, 2], canyon: [6, 6], marsh: [20, 20], keep: [180, 180],
  heights: [39, 40], underway: [57, 57], spire: [61, 62], wood: [28, 28]
}
const offsets = [240, 300, 360, 420, 480]
const out = resolve('out/emberthrone-regions', gpu)
mkdirSync(out, { recursive: true })
const h = await openCart('emberthrone_auto', {
  gpu, seed: 1, tag: 'regions',
  load: { preferredSize: { width: 1920, height: 1080 }, firstCommand: 'env ADV_QUALITY=3 ADV_NO_HUD=1' }
})
try {
  await h.step(240)
  assert.equal(h.gpu, gpu)
  assert.equal(await h.read('cw.quality'), 3)
  for (const [name, [route, finish]] of Object.entries(routes)) {
    const start = await h.command('from ' + route)
    assert.equal(start.from, route, name)
    const shots = offsets.map(frame => ({ frame, shot: resolve(out, 'r' + name + '-' + frame + '.png') }))
    for (const { shot } of shots) rmSync(shot, { force: true })
    const results = await h.looks(offsets.at(-1), shots)
    assert.equal(await h.read('game.route'), finish, name)
    assert.deepEqual(results.map(r => r.frame), offsets, name)
    for (const { shot } of shots) {
      const png = readFileSync(shot)
      assert.equal(png.readUInt32BE(16), 1920, shot)
      assert.equal(png.readUInt32BE(20), 1080, shot)
    }
    for (const key of ['cw.three.undrawn', 'bot.stuck', 'game.deaths'])
      assert.equal(await h.read(key), 0, name + ' ' + key)
  }
} finally {
  await h.close()
}
execFileSync(process.execPath, ['tests/emberthrone-look.mjs', out], { stdio: 'inherit' })
