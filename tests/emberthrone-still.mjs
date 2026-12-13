// emberthrone still world gate: the eight region nodes' world matrices are kept by the game (world_still in
// games/emberthrone/world.c, cw_render3d_set_world_static), so the engine's once-a-view update of the scene's world
// matrices leaves their objects alone, and the picture is the one the engine's whole update gave.
// emberthrone_auto on romdev, a deterministic load, twice: this build's way, and the regions walked by the engine again
// (ADV_PROBE_WORLD_ENGINE=1). Both runs do the same things on the same frames:
//   areas    the bot placed along the route ('from <point>') in every area and run on, the camera following it: SHOTS
//            frames STEP apart in each
//   movers   every object of the world that changes (a chest's lid, a gate, a door, a lever's arm, a cracked wall, a
//            pickup) looked at by a held camera, shut and then open
//   kept     the 'still' command after each: how many of the regions' objects hold a world matrix other than the one a
//            whole update gives (it must be none)
// Held: every frame the same to the bit between the two runs; every mover seen to change (its shut and open frames
// differ); no stale matrix; the engine's count of subtrees left alone (render.world_static_skipped) higher by the eight
// regions this build's way.
// Controls, which must fail: one part of a chest lifted through three.c with no update ('still raw': what nothing in
// the game does): the kept run must report stale matrices and its frame must differ from the engine run's, which draws
// the part lifted; and the frames compare on two frames of one run (the camera moves: they must differ).
// Run: node tests/emberthrone-still.mjs [--gpu gl|webgpu] [--areas -1,1,12,22,28,39,57,61,183] [--out dir] [--diag]
// (--diag: this build's run alone, each look with a stale matrix named)
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { openCart } from './lib/romdev.mjs';
import { readPng } from './lib/png.mjs';

const arg = (n, d) => { const i = process.argv.indexOf(n); return i > 0 ? process.argv[i + 1] : d; };
const gpu = arg('--gpu', 'gl');
const AREAS = arg('--areas', '-1,1,12,22,28,39,57,61,183').split(',').map(Number);
const OUT = resolve(arg('--out', 'out/emberthrone/still'));
const WARM = 240, SHOTS = 6, STEP = 40;
// a route point in each region (meadow, canyon, marsh, keep, heights, underway, spire, wood): its objects are live there
const ROUTE_OF = [1, 12, 22, 183, 39, 57, 61, 28];
const KIND = ['shrine', 'chest', 'gate', 'door', 'cracked wall', 'lever', 'pickup'];
// the held camera by kind: metres back, metres up, pitch (degrees)
const CAM = { 1: [3.2, 2.4, -32], 2: [10, 4.5, -14], 3: [8, 4, -18], 4: [8, 4, -18], 5: [3.2, 2.4, -28], 6: [3.2, 2.4, -32] };
mkdirSync(OUT, { recursive: true });

async function run(engine) {
  const tag = engine ? 'engine' : 'kept';
  // (both runs get an env request with the load, so their frames line up: a request takes a frame)
  const h = await openCart('emberthrone_auto', { gpu, seed: 1, tag: `still-${gpu}-${tag}`, load: { firstCommand: `env ${engine ? 'ADV_PROBE_WORLD_ENGINE=1' : 'ADV_PROBE_WORLD_KEPT=1'} -- test_run` } });
  const out = { areas: {}, movers: {}, stale: [], skipped: [] };
  const still = async (at) => { const r = await h.command('still'); out.stale.push(r.stale); if (r.stale) console.log(`${gpu} ${tag} ${at}: ${r.stale} stale: ${r.which}`); return r; };
  try {
    await h.command('quality high');
    for (const route of AREAS) {
      if (route >= 0) await h.command(`from ${route}`);
      await h.step(WARM);
      const files = [];
      for (let i = 0; i < SHOTS; i++) {
        await h.step(STEP);
        const f = join(OUT, `${gpu}-${tag}-area${route}-${i}.png`);
        await h.shot(f);
        files.push(f);
      }
      const st = await h.state();
      out.skipped.push(st['render.world_static_skipped']);
      out.areas[route] = { files, region: st['game.region'] };
      out.info = await still(`route point ${route}`);
    }
    // every object, by region
    const objs = [];
    for (let i = 0; i < out.info.objs; i++) { const o = await h.command(`still obj ${i} 0`); if (CAM[o.kind]) objs.push(o); }
    for (let rg = 0; rg < ROUTE_OF.length; rg++) {
      const mine = objs.filter((o) => o.region === rg);
      if (!mine.length) continue;
      await h.command(`from ${ROUTE_OF[rg]}`);
      await h.step(30);
      for (const o of mine) {
        const [back, up, pitch] = CAM[o.kind];
        // (a gate, a door and a wall are looked at across their width; a chest and a lever from their front)
        const yaw = o.kind >= 2 && o.kind <= 4 ? o.yaw + Math.PI / 2 : o.yaw;
        await h.command(`groundcam ${(o.x + Math.sin(yaw) * back).toFixed(2)} ${(o.z + Math.cos(yaw) * back).toFixed(2)} ${up} ${pitch} ${(yaw * 180 / Math.PI).toFixed(2)}`);
        await h.command(`still obj ${o.obj} 0`);
        await h.step(4);
        const shut = join(OUT, `${gpu}-${tag}-obj${o.obj}-shut.png`), open = join(OUT, `${gpu}-${tag}-obj${o.obj}-open.png`);
        await h.shot(shut);
        await h.command(`still obj ${o.obj} 1`);
        await h.step(4);
        await h.shot(open);
        await still(`object ${o.obj} open`);
        out.movers[o.obj] = { ...o, shut, open };
      }
    }
    // the control: a chest's part lifted through three.c, no update (the camera still held on the last chest looked at)
    const chest = Object.values(out.movers).filter((o) => o.kind === 1).pop();
    if (chest) {
      const [back, up, pitch] = CAM[1];
      await h.command(`from ${ROUTE_OF[chest.region]}`);
      await h.step(30);
      await h.command(`groundcam ${(chest.x + Math.sin(chest.yaw) * back).toFixed(2)} ${(chest.z + Math.cos(chest.yaw) * back).toFixed(2)} ${up} ${pitch} ${(chest.yaw * 180 / Math.PI).toFixed(2)}`);
      await h.step(4);
      await h.command(`still raw ${chest.obj}`);
      await h.step(4);
      out.raw = join(OUT, `${gpu}-${tag}-raw.png`);
      await h.shot(out.raw);
      out.rawStale = (await h.command('still')).stale;
    }
    // Keep the edge views above, then face the doors from the path.
    // The old view can show a pier instead of the shut leaf. Use the
    // reverse face because the keep drops away on the far side.
    for (const o of objs.filter(o => o.kind === 3)) {
      await h.command('from ' + ROUTE_OF[o.region]);
      await h.step(35);
      const yaw = o.yaw + Math.PI;
      await h.command(`groundcam ${o.x + Math.sin(yaw)*7} ${o.z + Math.cos(yaw)*7} 2.6 -8 ${yaw*180/Math.PI}`);
      const face = [];
      for (const done of [0, 1]) {
        await h.command(`still obj ${o.obj} ${done}`);
        await h.step(30);
        const f = join(OUT, `${gpu}-${tag}-door${o.obj}-${done}.png`);
        await h.shot(f);
        face.push(f);
      }
      out.movers[o.obj].face = face;
      await still('door ' + o.obj + ' from the path');
    }
    return out;
  } finally { await h.close(); }
}
function differ(a, b) {
  const A = readPng(a), B = readPng(b);
  if (A.w !== B.w || A.h !== B.h) return -1;
  let n = 0;
  for (let i = 0; i < A.rgb.length; i += 3) if (A.rgb[i] !== B.rgb[i] || A.rgb[i + 1] !== B.rgb[i + 1] || A.rgb[i + 2] !== B.rgb[i + 2]) n++;
  return n;
}
let bad = 0;
const say = (good, what) => { if (!good) bad++; console.log(`${good ? 'ok  ' : 'FAIL'} ${what}`); };
const kept = await run(false);
if (process.argv.includes('--diag')) process.exit(0);
const eng = await run(true);
say(kept.info.kept === 1 && eng.info.kept === 0, `${gpu} the regions kept by the game in one run (${kept.info.objects} objects in ${kept.info.regions} regions) and by the engine in the other`);
for (const route of AREAS) {
  const a = kept.areas[route], b = eng.areas[route];
  const d = a.files.map((f, i) => differ(f, b.files[i]));
  say(d.every((x) => x === 0), `${gpu} route point ${route} (region ${a.region}): ${SHOTS} frames with the camera moving against the engine's whole update: ${d.every((x) => x === 0) ? 'the same to the bit' : `pixels that differ ${d.join(', ')}`}`);
}
for (const o of Object.values(kept.movers)) {
  const e = eng.movers[o.obj];
  if (o.face) {
    say(o.face.every((f, i) => differ(f, e.face[i]) === 0), `${gpu} door ${o.obj} from the path matches the full update in both states`);
    // Count substantial changes in the middle of the doorway. Moving
    // foliage around its edges or a little temporal noise cannot pass.
    const [a, b] = o.face.map(f => readPng(f));
    let changed = 0, total = 0;
    for (let y = Math.floor(a.h*.42); y < a.h*.58; y++) for (let x = Math.floor(a.w*.46); x < a.w*.54; x++) {
      const j = 3*(y*a.w+x);
      if (Math.abs(a.rgb[j]-b.rgb[j]) + Math.abs(a.rgb[j+1]-b.rgb[j+1]) + Math.abs(a.rgb[j+2]-b.rgb[j+2]) > 60) changed++;
      total++;
    }
    say(changed > total/2, `${gpu} door ${o.obj} clears the opening (${changed}/${total} centre pixels changed)`);
  }
  const ds = differ(o.shut, e.shut), dop = differ(o.open, e.open), moved = differ(o.shut, o.open);
  say(ds === 0 && dop === 0, `${gpu} object ${o.obj} (${KIND[o.kind]}, region ${o.region}) shut and open against the engine's whole update: ${ds === 0 && dop === 0 ? 'the same to the bit' : `pixels that differ ${ds}, ${dop}`}`);
  say(moved > 0, `${gpu} object ${o.obj} (${KIND[o.kind]}) seen to change: ${moved} pixels between shut and open`);
}
say(kept.stale.every((x) => x === 0) && eng.stale.every((x) => x === 0), `${gpu} no stale world matrix in the regions over ${kept.stale.length} looks (kept ${Math.max(...kept.stale)}, engine ${Math.max(...eng.stale)})`);
say(kept.skipped.every((x, i) => x === eng.skipped[i] + kept.info.regions), `${gpu} subtrees the engine's update left alone: ${kept.skipped.join(',')} against ${eng.skipped.join(',')}`);
{
  const a = kept.areas[AREAS[0]].files;
  const c = differ(a[0], a[SHOTS - 1]);
  say(c > 0, `${gpu} control (two frames of one run) differs as it must: ${c} pixels`);
}
if (kept.raw) {
  const c = differ(kept.raw, eng.raw);
  say(kept.rawStale > 0 && eng.rawStale === 0, `${gpu} control (a part lifted through three.c, no update): ${kept.rawStale} stale matrices kept, ${eng.rawStale} under the engine's update, as it must`);
  say(c > 0, `${gpu} control (the same): the kept frame differs from the engine's as it must: ${c} pixels`);
} else say(false, `${gpu} no chest for the control`);
process.exit(bad ? 1 : 0);
