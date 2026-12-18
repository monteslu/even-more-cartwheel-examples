// Run from the repository root after configuring build/jewels-sim (games/jewels/README.md).
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { mkdirSync, mkdtempSync, readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';

const cli = process.env.CW || '../cartwheel-engine/cw';
const plan = 'tests/jewels-payments.json';
mkdirSync('out', { recursive: true });
const work = mkdtempSync('out/jewels-payments-');
const run = join(work, 'run');
console.log('Jewels payment replay:', work);

function cw(expected, ...args) {
  const result = spawnSync(cli, args, { encoding: 'utf8' });
  if (result.error) throw result.error;
  assert.equal(result.status, expected, result.stderr + result.stdout);
  return JSON.parse(result.stdout);
}

assert.equal(cw(0, 'test', plan, '--out', run).ok, true);

// Price the same two clears one point too low. Require both returns to expose the difference.
const { rewardLoops } = JSON.parse(readFileSync(plan, 'utf8'));
rewardLoops[0].flows['game.clears']--;
const control = join(work, 'control.json');
writeFileSync(control, JSON.stringify({ rewardLoops }));
const result = cw(1, 'check', run, control);
assert.equal(result.code, 'ASSERTION_FAILED');
assert.equal(result.failure.op, 'rewardLoop');
assert.equal(result.failure.field, 'game.score');
assert.deepEqual(result.failure.trips.map(t => [t.through, t.actual, t.gain]), [[757, 605, 1], [960, 695, 1]]);
console.log('ok   90 per clear passes, 89 leaves a point unexplained at frames 757 and 960');
