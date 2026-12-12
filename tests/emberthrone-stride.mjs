// node tests/emberthrone-stride.mjs [gl|webgpu]
// Use the playable cart. The second run on the level road starts from
// rest with a different idle phase than the first, then brakes in place.
import assert from 'node:assert/strict'
import { mkdirSync, rmSync } from 'node:fs'
import { resolve } from 'node:path'
import { openCart, call } from './lib/romdev.mjs'

const gpu = process.argv[2] ?? 'gl'
assert.ok(['gl', 'webgpu'].includes(gpu))
const steps = [[20], [2, { start: true }], [18], [2, { start: true }], [1],
  [56, { east: true }], [41], [120, { axes: { ly: -1 } }], [90],
  [90, { axes: { ly: -1 } }], [60]].map(([frames, port = {}]) => ({ frames, input: { ports: [port] } }))

async function capture(control) {
  const dir = resolve('out/emberthrone-stride', gpu)
  mkdirSync(dir, { recursive: true })
  const path = resolve(dir, 'stride.cwfd')
  const h = await openCart('emberthrone', {
    gpu, seed: 1, tag: 'stride',
    load: { preferredSize: { width: 1920, height: 1080 },
      firstCommand: 'env ADV_QUALITY=3 ADV_NO_HUD=1' + (control ? ' ADV_PROBE_SLOWBLEND=1' : '') }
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
function drift({ bones, trace }, begin, end) {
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
      if (Math.max(a[j+1], b[j+1]) > .13) continue
      const [x, z] = point(a), [u, v] = point(b)
      const distance = Math.hypot(u - x, v - z)
      sum += distance
      peak = Math.max(peak, distance)
      count++
    }
  }
  assert.ok(count >= 8, 'too few near-ground samples')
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

const revised = await capture(false), old = await capture(true)
assert.ok(assess(revised), 'excessive low ankle motion')
assert.ok(!assess(old), 'the original slow blend should fail')
for (let i = 0; i < revised.trace.length; i++)
  assert.deepEqual(revised.trace[i].slice(6, 11), old.trace[i].slice(6, 11), 'changed movement at row ' + i)
