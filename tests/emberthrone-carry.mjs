// node tests/emberthrone-carry.mjs [gl|webgpu]
// Compare two cycles of the same 5.4 m/s run on the snow pass. Without
// the carry layer the whole chest follows an exaggerated unladen jog.
import assert from 'node:assert/strict'
import { openCart } from './lib/romdev.mjs'

const gpu = process.argv[2] ?? 'gl'
assert.ok(['gl', 'webgpu'].includes(gpu))

async function capture(control) {
  const h = await openCart('emberthrone_auto', {
    gpu, seed: 1, tag: 'carry',
    load: { preferredSize: { width: 1920, height: 1080 },
      firstCommand: 'env ADV_QUALITY=3 ADV_NO_HUD=1' + (control ? ' ADV_PROBE_NOCARRY=1' : '') }
  })
  try {
    await h.step(240)
    await h.command('from 41')
    await h.step(240)
    assert.equal(h.gpu, gpu)
    await h.command('motion rec 120')
    await h.step(122)
    const { rows, bones } = await h.command('motion info')
    assert.equal(rows, 120)
    const trace = []
    for (let i = 0; i < rows; i += 30) trace.push(...await h.command('motion get ' + i + ' 30'))
    assert.equal(trace.length, rows)
    assert.ok(trace.every(r => Math.abs(r[6] - 5.4) < .01))
    for (const key of ['view.cam_blocked', 'game.deaths', 'bot.stuck', 'cw.three.undrawn'])
      assert.equal(await h.read(key), 0, key)
    return Object.fromEntries(bones.map((name, i) => [name, trace.map(r => r.slice(17 + 7*i, 24 + 7*i))]))
  } finally {
    await h.close()
  }
}

// Largest separation between any two orientations, in degrees.
// q and -q describe the same rotation.
function arc(samples) {
  let min = 1
  for (const a of samples) for (const b of samples)
    min = Math.min(min, Math.abs(a[0]*b[0] + a[1]*b[1] + a[2]*b[2] + a[3]*b[3]))
  return Math.acos(min) * 360 / Math.PI
}

function evaluate(pose) {
  const chest = arc(pose.Chest), right = arc(pose.HandR), left = arc(pose.HandL)
  console.log(gpu, { chest, right, left })
  return chest > 20 && chest < 50 && right > 20 && right < 55 && left > right + 12
}

const carried = await capture(false)
const unladen = await capture(true)
assert.ok(evaluate(carried), 'expected a live torso and shorter carrying arc')
assert.ok(!evaluate(unladen), 'control should lose the asymmetric arm swing')
for (const bone of ['Hips', 'FootL', 'FootR'])
  assert.deepEqual(carried[bone], unladen[bone], bone + ' changed under the upper body layer')
