// node tests/emberthrone-focus.mjs [gl|webgpu]
// Exercise the retail Start sequence, including an interrupted push.
import assert from 'node:assert/strict'
import { call, openCart } from './lib/romdev.mjs'

const gpu = process.argv[2] ?? 'gl'
for (const [quality, skip] of [[3, false], [3, true], [2, false]]) {
  const h = await openCart('emberthrone', {
    gpu, seed: 1, tag: 'portrait', load: { firstCommand: 'env ADV_QUALITY=' + quality }
  })
  try {
    assert.equal(h.gpu, gpu)
    async function check(stage, expected) {
      const pass = (await h.command('pipeline')).passes.find(p => p.name === 'dof')
      assert.equal(pass?.ran, expected, stage + ' quality ' + quality)
    }
    await h.step(65)
    await check('title', false)
    await call('input', { op: 'sequence', steps: [
      { input: { ports: [{ start: true }] }, frames: 2 },
      { input: { ports: [{}] }, frames: 18 },
      { input: { ports: [{ start: true }] }, frames: 2 },
      { input: { ports: [{}] }, frames: 1 }
    ] }, h.session)
    await h.step(80)
    await check('Guide', quality === 3)
    assert.equal(await h.read('tale.mouth_ok'), 1)
    if (skip) {
      await call('input', { op: 'press', button: 'east', frames: 100 }, h.session)
      await h.step(12)
    } else await h.step(165)
    await check(skip ? 'skip' : 'two-shot', false)
    const ticks = await h.read('tale.scene_ticks')
    await h.step(10)
    assert.equal(await h.read('tale.scene_ticks'), ticks + (skip ? 0 : 10))
    console.log(gpu, quality, skip ? 'skip' : 'cut', 'passed')
  } finally { await h.close() }
}
