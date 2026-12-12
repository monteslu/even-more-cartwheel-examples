// node tests/emberthrone-stride.mjs [gl|webgpu] [--reverse|--pivot|--pivot-right|--pivot-late]
// Use the playable cart. The second run on the level road starts from
// rest with a different idle phase than the first, then brakes in place.
import assert from 'node:assert/strict'
import { mkdirSync, rmSync } from 'node:fs'
import { resolve } from 'node:path'
import { openCart, call } from './lib/romdev.mjs'

const gpu = process.argv[2] ?? 'gl'
assert.ok(['gl', 'webgpu'].includes(gpu))
const late = process.argv.includes('--pivot-late')
const pivot = late || process.argv.includes('--pivot') || process.argv.includes('--pivot-right')
const lead = late ? 52 : process.argv.includes('--pivot-right') ? 22 : 50
const reverse = pivot || process.argv.includes('--reverse')
const disable = pivot ? ' ADV_PROBE_NOPIVOT=1' : reverse ? ' ADV_PROBE_NOLEAD=1' : ' ADV_PROBE_SLOWBLEND=1'
const finish = reverse
  ? [[lead, { axes: { ly: -1 } }], [58, { axes: { ly: 1 } }], [92-lead]]
  : [[90, { axes: { ly: -1 } }], [60]]
const steps = [[20], [2, { start: true }], [18], [2, { start: true }], [1],
  [56, { east: true }], [41], [120, { axes: { ly: -1 } }], [90],
  ...finish].map(([frames, port = {}]) => ({ frames, input: { ports: [port] } }))

async function capture(control) {
  const dir = resolve('out/emberthrone-stride', gpu)
  mkdirSync(dir, { recursive: true })
  const path = resolve(dir, reverse ? 'reverse.cwfd' : 'stride.cwfd')
  const h = await openCart('emberthrone', {
    gpu, seed: 1, tag: 'stride',
    load: { preferredSize: { width: 1920, height: 1080 },
      firstCommand: 'env ADV_QUALITY=3 ADV_NO_HUD=1' + (control ? disable : '') }
  })
  try {
    assert.equal(h.gpu, gpu)
    await call('frame', { op: 'record', steps, frames: 500, path, downscale: 8, maxSeconds: 400,
      commandsAt: [{ frame: 60, command: 'from 2' }, { frame: 100, command: 'motion rec 390' }]
    }, h.session, { timeoutMs: 450000 })
    const { bones, rows } = await h.command('motion info')
    assert.equal(rows, 390)
    const trace = []
    for (let i = 0; i < rows; i += 30) trace.push(...await h.command('motion get ' + i + ' 30'))
    assert.equal(trace.length, rows)
    if (pivot) {
      const i = 250 + lead
      assert.ok(trace[i][10] > trace[i-1][10] && trace[i-1][10] < trace[i-2][10])
      return { bones, trace }
    }
    if (reverse) {
      assert.ok(trace[300][10] > trace[299][10] && trace[299][10] < trace[298][10])
      assert.ok(trace.slice(300, 304).every(r => r[4] < 0 && !r[11] && !r[12] && !r[13]))
      assert.ok(trace[304][12], 'expected a threat after the turn starts')
      return { bones, trace }
    }
    assert.ok(trace.slice(250, 340).every(r => r[6] === 5.4))
    assert.ok(trace.slice(340, 370).every(r => r[6] === 0))
    assert.ok(trace.slice(249, 370).every(r => Math.abs(r[9] - trace[249][9]) < .005))
    return { bones, trace }
  } finally {
    await h.close()
    rmSync(path, { force: true })
  }
}

// Use the drawn root and yaw to project each ankle onto the level
// ground. Count low ankles as a proxy for contact, including toe-off.
function drift({ bones, trace }, begin, end, minimum = 8, height = .13) {
  let sum = 0, count = 0, peak = 0
  for (const foot of ['FootL', 'FootR']) {
    const index = bones.indexOf(foot)
    assert.ok(index >= 0)
    const j = 21 + 7 * index
    const point = r => {
      const c = Math.cos(r[7]), s = Math.sin(r[7])
      return [r[8] + c*r[j] + s*r[j+2], r[10] - s*r[j] + c*r[j+2]]
    }
    for (let i = begin; i < end; i++) {
      const a = trace[i-1], b = trace[i]
      if (Math.max(a[j+1], b[j+1]) > height) continue
      const [x, z] = point(a), [u, v] = point(b)
      const distance = Math.hypot(u - x, v - z)
      sum += distance
      peak = Math.max(peak, distance)
      count++
    }
  }
  assert.ok(count >= minimum, 'too few near-ground samples')
  return { count, mean: sum / count, peak, sum }
}

function assess(run) {
  const first = drift(run, 40, 70), launch = drift(run, 250, 280)
  const stride = drift(run, 280, 340), brake = drift(run, 340, 370)
  console.log(gpu, { first, launch, stride, brake })
  return first.mean < .055 && launch.mean < .055 && first.peak < .105 && launch.peak < .105 &&
    Math.abs(first.mean - launch.mean) < .005 && Math.abs(first.peak - launch.peak) < .005 &&
    stride.mean < .01 && brake.mean < .015 && brake.peak < .065
}

// During the first four ticks of the reversal, the body turns right
// before a threat comes into view. Measure the head relative to the root.
function leads({ bones, trace }) {
  const head = bones.indexOf('Head')
  assert.ok(head >= 0)
  const j = 17 + 7 * head
  const yaw = trace.slice(299, 304).map(r => {
    const [x, y, z, w] = r.slice(j, j+4)
    return Math.atan2(2*(w*y + x*z), 1 - 2*(x*x + y*y)) * 180 / Math.PI
  })
  console.log(gpu, 'head yaw', yaw.map(Math.round))
  return yaw[4] < -15 && yaw[4] > -35 &&
    yaw.slice(1).every((angle, i) => angle < yaw[i] && yaw[i] - angle < 13)
}

const revised = await capture(false), old = await capture(true)
if (late) {
  // Two ticks later the foot already touches the road. Leave it alone.
  assert.ok(revised.trace[302][21 + 7*revised.bones.indexOf('FootL') + 1] < .13)
  assert.deepEqual(revised.trace, old.trace)
} else if (pivot) {
  // The controller reverses instantly and the body takes 17 ticks to turn.
  // Keep all the low samples and check the airborne approach too.
  const begin = 250 + lead, end = begin + 17
  const before = drift(old, begin, end, 6), after = drift(revised, begin, end, 6)
  console.log(gpu, lead, { before, after })
  assert.equal(after.count, before.count)
  assert.ok(after.peak < before.peak * .9 && after.sum < before.sum * .95)
  assert.ok(drift(revised, begin, end, 34, Infinity).peak <= drift(old, begin, end, 34, Infinity).peak)
  for (const [i, row] of revised.trace.entries()) {
    assert.deepEqual(row.slice(0,17), old.trace[i].slice(0,17), 'changed controller or target at ' + i)
    if (i < begin || i >= end) assert.deepEqual(row, old.trace[i], 'pivot outside turn at ' + i)
  }
} else if (reverse) {
  assert.ok(leads(revised), 'expected the head to lead the turn smoothly')
  assert.ok(!leads(old), 'head lead control should fail')
  for (const name of ['FootL', 'FootR']) {
    const j = 17 + 7 * revised.bones.indexOf(name)
    assert.ok(j >= 17)
    for (const [i, r] of revised.trace.entries())
      assert.deepEqual(r.slice(j, j+7), old.trace[i].slice(j, j+7), name + ' at row ' + i)
  }
} else {
  assert.ok(assess(revised), 'excessive low ankle motion')
  assert.ok(!assess(old), 'the original slow blend should fail')
}
for (let i = 0; i < revised.trace.length; i++)
  assert.deepEqual(revised.trace[i].slice(6, 11), old.trace[i].slice(6, 11), 'changed movement at row ' + i)
