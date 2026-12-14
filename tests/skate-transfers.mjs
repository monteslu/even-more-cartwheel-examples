// Transfer between parallel bars from standing starts in both stances.
// Sample the rendered deck and the mirrored, IK-solved rider each tick.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { readFileSync, writeFileSync, mkdirSync } from 'node:fs';
import { resolve } from 'node:path';
import { launch } from '../deps/cartwheel-engine/tests/agent/channel.mjs';
import { glPin, wgpuPin, scrubDisplay } from '../deps/cartwheel-engine/tools/lib/wgpu-pin.mjs';

if (!process.env.CW_GPU_SUITE_INNER) {
  const run = spawnSync(
    'node',
    ['deps/cartwheel-engine/tools/with-gpu-suite.mjs', 'skate-hop', 'node', process.argv[1]],
    { stdio: 'inherit', env: { ...process.env, CW_GPU_SUITE_INNER: '1' } },
  );
  process.exit(run.status ?? 1);
}
const gpu = process.env.CW_GPU || 'gl';
const pin = gpu === 'webgpu' ? wgpuPin() : glPin();
const exe = JSON.parse(readFileSync('build/native/apps/skate_auto.json')).binary;
mkdirSync('out', { recursive: true });
for (const [park, cycles, dir, pop, grind] of [
  [0, 7, 1, 153, 185],
  [2, 3, -1, 151, 183],
])
  for (const goofy of [0, 1]) {
    const pad = resolve('out/transfer-' + process.pid + '.txt');
    const lines = ['0 0 0 -'];
    for (let j = 1; j <= cycles; j++) lines.push(j * 2 + ' 0 0 r', j * 2 + 1 + ' 0 0 -');
    for (const [tick, sx, sy, btn] of [
      [0, 0, 1, '-'],
      [109, 0, 1, 'o'],
      [120, 0, 0, '-'],
      [146, 0, 0, 'i'],
      [147, 0, 0, '-'],
      [pop, dir, 0, 'o'],
      [pop + 1, 0, 0, '-'],
      [grind, 0, 0, 'i'],
      [grind + 1, 0, 0, '-'],
    ])
      lines.push([tick + 25, sx, sy, btn].join(' '));
    writeFileSync(pad, lines.join('\n') + '\n');
    const env = {
      ...process.env,
      ...pin?.env,
      CW_GPU: gpu,
      SDL_AUDIODRIVER: 'dummy',
      SDL_VIDEODRIVER: 'offscreen',
      CW_START_PAUSED: '1',
      CW_FRAMES: '99999',
      SKATE_PAD: pad,
      SKATE_PLAYERS: '1',
      SKATE_MODE: '0',
      SKATE_PARK: String(park),
      SKATE_GOOFY: String(goofy),
      SKATE_HOPLOG: '1',
    };
    scrubDisplay(env);
    const game = await launch(exe, [], env, { timeoutMs: 60000 });
    try {
      await game.call('step 250', 180000);
      // Tick, grind age (negative in air), yaw, foot error, hip and deck heights,
      // hip and head lateral positions, front and back hand heights, deck quaternion z.
      const samples = game
        .output()
        .split('\n')
        .filter((l) => l.startsWith('hop-pose '))
        .map((l) => l.split(' ').slice(1).map(Number));
      const rows = [...new Map(samples.map((row) => [row[0], row])).values()];
      const air = rows.filter((r) => r[1] < 0);
      assert.ok(
        air.length === (park === 0 ? 37 : 34) && rows[0][1] === 0 && rows.at(-1)[1] >= 30,
        'missing transfer',
      );
      const peak = Math.max(...rows.slice(1).map((r, i) => Math.abs(r[2] - rows[i][2])));
      assert.ok(peak < 0.09, 'abrupt deck yaw ' + peak);
      assert.ok(
        rows.every((r) => r[3] < 0.005),
        'shoe slipped',
      );
      const mid = air.find((r) => r[1] === -21);
      assert.ok(mid[2] * dir > 0.29 && Math.abs(rows.at(-1)[2]) < 0.01, 'deck never turned or straightened');
      assert.ok(mid[5] > 0.19 && mid[4] - mid[5] < 0.68, 'knees did not tuck');
      assert.ok((mid[6] - rows[0][6]) * dir > 0.08, 'hips did not travel toward the catch');
      assert.ok((mid[7] - rows[0][7]) * dir > 0.035, 'head did not follow the transfer');
      assert.ok(mid[8] > mid[9] && air.some((r) => r[10] > 0.1), 'missing counterbalance or nose lift');
      console.log({ gpu, park, goofy, peakDegrees: (peak * 180) / Math.PI });
    } finally {
      game.close();
    }
  }
