// node tests/emberthrone-lock.mjs [gl|webgpu] [--walk]
// A clear sightline can still leave the hero outside the picture.
// Check the actual view direction while locking onto the second pair.
import assert from 'node:assert/strict'
import { openCart } from './lib/romdev.mjs'

const gpu = process.argv[2] ?? 'gl'
assert.ok(['gl', 'webgpu'].includes(gpu))
const fields = ['cam.pos', 'cam.forward', 'player.x', 'player.y', 'player.z', 'game.target', 'view.cam_lock']

// Project the hero's chest into the 16:9 gameplay camera (60 degree vertical FOV).
function framed(f) {
  const [x, y, z] = f['cam.forward']
  const [a, b, c] = f['cam.pos']
  const dx = f['player.x'][0]/100 - a
  const dy = f['player.y'][0]/100 + 1.15 - b
  const dz = f['player.z'][0]/100 - c
  const depth = x*dx + y*dy + z*dz
  const horizontal = Math.hypot(x,z)
  const side = (z*dx - x*dz)/horizontal
  const up = horizontal*dy - y*(x*dx + z*dz)/horizontal
  const half = depth/Math.sqrt(3)
  return Math.abs(side) < half*16/9 && Math.abs(up) < half
}

const h = await openCart('emberthrone_auto', { gpu, seed: 1, tag: 'lock', load: {
  firstCommand: 'env ADV_QUALITY=3'
} })
try {
  await h.step(260)
  await h.command('from 6')
  const looks = await h.looks(415, Array.from({ length: 41 }, (_, i) => ({ frame: 375+i, fields })))
  assert.equal(looks.length, 41)
  assert.ok(looks.some(l => l.fields['game.target'] >= 0 && l.fields['view.cam_lock'] > .7))
  assert.ok(looks.some(l => l.fields['game.target'] < 0 && l.fields['view.cam_lock'] > .5))
  const missed = looks.filter(l => !framed(l.fields)).map(l => l.frame)
  assert.deepEqual(missed, [], 'hero out of frame during lock transition')
  const f = looks[20].fields
  assert.ok(!framed({ ...f, 'cam.forward': f['cam.forward'].map(n => -n) }))
  assert.ok(!framed({ ...f, 'cam.forward': [f['cam.forward'][2],0,-f['cam.forward'][0]] }))
  console.log(gpu, 'hero framed through acquisition and release, both controls rejected')
  if (process.argv.includes('--walk')) {
    // Walk the ramp in both directions. The dodge near its lip and
    // the approach to the chest are skipped by a jump to route 10.
    const trip = ['game.route', 'game.maul', 'player.y', 'game.deaths', 'bot.stuck', 'view.cam_blocked']
    assert.equal(await h.read('game.maul'), 0)
    let top = false, back = false
    for (let i = 0; i < 20 && !back; i++) {
      const samples = await h.looks(300, [100, 200, 300].map(frame => ({ frame, fields: trip })))
      for (const { fields: f } of samples) {
        for (const key of ['bot.stuck', 'game.deaths', 'view.cam_blocked'])
          assert.equal(f[key], 0, JSON.stringify(f))
        if (f['game.route'] >= 8 && f['player.y'][0] > 2500) top = true
        if (top && f['game.route'] >= 10 && f['player.y'][0] < 2200 && f['game.maul']) back = true
      }
    }
    assert.ok(top && back, 'walk up to the terrace and return with the chest reward')
    console.log(gpu, 'terrace cleared in both directions')
  }
} finally {
  await h.close()
}
