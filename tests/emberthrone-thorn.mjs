// node tests/emberthrone-thorn.mjs [gl|webgpu]
// Walk between the two fire bowls, climb to the dial, earn the sun key
// in combat and walk back down. A jump to the ring skips the ascent.
import assert from 'node:assert/strict'
import { openCart } from './lib/romdev.mjs'

const gpu = process.argv[2] ?? 'gl'
assert.ok(['gl', 'webgpu'].includes(gpu))
const h = await openCart('emberthrone_auto', {
  gpu, seed: 1, tag: 'thorn', load: { firstCommand: 'env ADV_QUALITY=3' }
})
const fields = ['game.route', 'player.y', 'player.z', 'game.boss_hp', 'game.keys', 'game.kills']
async function sample(frames = 1) {
  const [look] = await h.looks(frames, [{ frame: frames, fields }])
  const f = look.fields
  return {
    route: f['game.route'],
    height: f['player.y'][0],
    z: f['player.z'][0],
    boss: f['game.boss_hp'],
    keys: f['game.keys'],
    kills: f['game.kills']
  }
}
try {
  await h.step(240)
  await h.command('from 10')
  const start = await sample()
  assert.equal(start.route, 10)
  assert.equal(start.keys & 1, 0)
  assert.ok(start.height < 2200)
  assert.equal(await h.read('cw.quality'), 3)
  let duel = null
  const won = s => s.height >= 2650 && s.kills > duel.kills && !!(s.keys & 1)
  let s = start, summit = null, frames = 0
  // The canyon encounters before the stairs take about 1800 frames.
  while (frames < 5400 && s.route < 15) {
    frames += 90
    s = await sample(90)
    if (!duel && s.route === 12 && s.height >= 2650 && s.boss > 0 && !(s.keys & 1)) duel = s
    if (duel && !summit && won(s)) summit = s
  }
  console.log(gpu, { start, duel, summit, exit: s, frames })
  assert.ok(duel, 'missing boss encounter on the dial')
  assert.ok(summit, 'the Thornwarden must fall in the ring')
  assert.ok(s.route >= 15 && s.height < 2200 && (s.keys & 1), 'return to canyon with sun key')
  for (const key of ['bot.stuck', 'game.deaths', 'view.cam_blocked'])
    assert.equal(await h.read(key), 0, key)
  // Reject a different key, progress granted without combat and a win below the stair.
  assert.ok(!won({ ...summit, keys: 2 }))
  assert.ok(!won({ ...summit, kills: duel.kills }))
  assert.ok(!won({ ...summit, height: start.height }))
  // The later trip from the high bridge reaches the back of the same
  // wall. Walk its diagonal exit instead of spawning on the stair.
  await h.command('from 45')
  const bridge = await sample()
  assert.equal(bridge.route, 45)
  assert.ok(bridge.height > 3600)
  // Step 47 starts at the foot of the stair (z=104). Require another
  // six metres into the valley. Step 48 is beyond a separate encounter.
  const cleared = p => p.route >= 47 && p.z >= 11000 && p.height < 2200
  for (let i = 0; i < 30; i++) {
    s = await sample(180)
    if (cleared(s)) break
  }
  console.log(gpu, { bridge, descent: s })
  assert.ok(cleared(s), 'east wall blocked the return')
  for (const key of ['bot.stuck', 'game.deaths', 'view.cam_blocked'])
    assert.equal(await h.read(key), 0, key)
} finally {
  await h.close()
}
