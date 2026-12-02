// destructo ammunition path gate: one aim is one flight, whatever is loaded (games/destructo/tools/levelcheck.c
// --landing in the check cart on romdev). The launcher is aimed once, at level 1's structure, and each ammunition is
// fired with that same aim in the level made anew:
//   path     where the aim path (flown as the view draws it) reaches the ground is one place for all three (1 cm)
//   strike   where each really first strikes is one place for all three (within 0.5 m: the balls differ in size and a
//            charge goes off as it touches)
// Control, which must fail both: the speeds each ammunition had before (62, 40 and 28 m/s, AMMO_SPEED_CONTROL), where
// switching ammunition moved the landing by metres.
// Run: node tests/destructo-ammo-path.mjs [--gpu gl|webgpu]
import { runCheck } from './lib/romdev.mjs';
const gi = process.argv.indexOf('--gpu');
const gpu = gi > 0 ? process.argv[gi + 1] : 'gl';
const run = async (args) => {
  const r = await runCheck('levels', [...args, '--landing', '0'], { gpu });
  if (r.status !== 0) { console.log(`FAIL check run levels --landing ${args.join(' ')} exited ${r.status}\n${r.text.slice(-1500)}`); process.exit(1); }
  return r.rows.find((x) => x.phase === 'landing');
};
const checks = (r) => ({ path: r.pred_spread <= 0.01, strike: r.hit_spread <= 0.5 });
const fmt = (p) => p.map((q) => `(${q.map((v) => v.toFixed(2)).join(', ')})`).join(' ');
const describe = (r) => `${r.name}, one aim (yaw ${r.yaw.toFixed(3)}, pitch ${r.pitch.toFixed(3)}): the path lands at ${fmt(r.pred)} (${r.pred_spread.toFixed(3)} m apart), the flights strike at ${fmt(r.hit)} (${r.hit_spread.toFixed(2)} m apart)`;
let bad = 0;
const r = await run([]);
const why = Object.entries(checks(r)).filter(([, v]) => !v).map(([k]) => k);
if (why.length) { bad++; console.log(`FAIL ${describe(r)}\n     fails: ${why.join(', ')}`); } else console.log(`ok   ${describe(r)}`);
const c = await run(['--opt', 'AMMO_SPEED_CONTROL=1']);
const cc = checks(c);
for (const k of ['path', 'strike']) {
  if (!cc[k]) console.log(`ok   control (the old speeds) fails its ${k} check as it must: ${describe(c)}`);
  else { bad++; console.log(`CONTROL PASSED (a failure): ${k}: ${describe(c)}`); }
}
process.exit(bad ? 1 : 0);
