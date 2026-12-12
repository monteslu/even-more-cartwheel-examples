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
    if (!skip) {
      // Hold on the listener during the third line, then show both
      // speakers again while the player chooses a reply.
      await h.step(500)
      await check('listening', quality === 3)
      await h.step(350)
      await check('reply', false)
      for (const field of ['dir.blocked_frames', 'dir.away_frames', 'dir.reversals', 'speech.missing'])
        assert.equal(await h.read(field), 0, field)
    }
    console.log(gpu, quality, skip ? 'skip' : 'cut', 'passed')
  } finally { await h.close() }
}

// The king's reverse shot stays focused until control returns to the player.
const court = await openCart('emberthrone_auto', {
  gpu, seed: 1, tag: 'court', load: { firstCommand: 'env ADV_STORY=1 ADV_QUALITY=3 ADV_GOD=1 -- test_run' }
})
try {
  assert.equal(court.gpu, gpu)
  await court.command('from 183')
  await court.step(300)
  assert.equal((await court.command('tale scene king_intro')).scene, 1)
  for (const [stage, frames, expected] of [
    ['king', 140, true], ['wanderer', 160, true], ['fight', 280, false]
  ]) {
    await court.step(frames)
    const pass = (await court.command('pipeline')).passes.find(p => p.name === 'dof')
    assert.equal(pass?.ran, expected, stage)
    const ticks = await court.read('tale.scene_ticks')
    await court.step(2)
    assert.equal(await court.read('tale.scene_ticks'), ticks + (expected ? 2 : 0), stage)
  }
  assert.equal(await court.read('tale.mouth_ok'), 1)
  console.log(gpu, 'court passed')
} finally { await court.close() }
