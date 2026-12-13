// emberthrone hair check: the hair, the beards and the lancers' coats on spring
// bones (view.c SWING, cartwheel's SpringBone3D), measured from the bones on romdev with a pad script played as one
// ranged call (seed 1, the play camera): run up the road, stop, run, turn right, run, stop, then turn about at a run and
// stop. The cart's recorder ("hair rec") keeps, each tick, each chain's lag (its tip from where its bone alone would
// carry it: the old rig, whose hair was skinned to the head and whose coat to the hips and the legs) and its depth in
// the body (hair: its moving joints and the points halfway between them in the skull, the jaw, the neck or the
// shoulders; a garment: its surface, sampled five by five in each panel, in the thighs, the shins or the feet; the same
// capsules the springs keep them out of), and the figure's skeleton modifier time. Each figure with parts that swing
// is measured, the player wearing it ("hair wear"): the wayfarer (her own, her two locks), the warden and the Ember
// King (beards), a lancer (long hair, a coat) and the Tidecaller (long hair, a robe to the floor open down the front). Per group of chains:
//   turn    each turn (the easing turn right, the turn about): the largest swing of the tips from where they hang at
//           rest, and the shift at which their swing's rise best follows the head's turn rate (reported)
//   settle  each stop from a run: the largest swing in the two seconds after it, and the ticks until the swing stays
//           under a fifth of that peak (and under 2 cm)
//   rest    the last second of each stand (up to 8 ticks before the next start): jitter, what is left of each tip's
//           motion after a 5-tick running mean (the idle's slow sway passes; a tick-to-tick shake does not), root mean
//           square and largest (mm)
//   clip    the deepest any chain or garment gets into the body over the whole run (mm; below 0 it stays clear by that
//           much), and the old rig's (the same chains carried by their bone) over the same run, reported
//   legs    (a robe to the floor) the legs as drawn against the cloth as drawn: the figure's glb skinned from its whole
//           skeleton every second tick ("hair pose"), and how far any part of the legs (the outfit's, the skin's) that
//           came out through the cloth lies outside it (lib/robe-legs.mjs; a leg out through the robe's opening or
//           under its hem is not through it)
//   sail    (a robe) how high its hem rises toward the hips over the run, as a share of its length (lib/robe-legs.mjs
//           robeSail): 0.75 at most; the same poses through the robe as 0.63.0 weighted it (its front panels carried
//           rigidly by the thighs, a raised thigh standing a panel out level with the hips) must fail it
//   shade   (a robe) its lit cloth as drawn, from the body's native-scale crops: the share of pixels that step against
//           their neighbours (shadow acne streaks the cloth), SHADE_BAR at most; control "shadow2" (the cloth casting both
//           faces, zero sun bias and exaggerated weave relief) must fail it
// Bars (PASS needs all, for every group): each turn swings the tips 10 mm or more (short chains, the locks and the
// beards, 6); each stop swings them 5 mm or more (short 3) and they settle within 60 ticks; at rest jitter at most
// 0.1 mm root mean square, or the figure's own idle jitter at its head joint where that is more (the hair adds no shake
// of its own to the body's), and 0.3 mm largest; clip at most 1 mm. (The clips are keyed at 30 Hz and played linearly
// at 60, so at a stand the whole body moves in straight pieces two ticks long, a kink every second tick: the head
// joint's jitter through the same filter is 0.2 to 0.44 mm by figure and the hair hanging from it keeps 0.1 to 0.12 mm,
// about a third to a half of it. At the play camera a pixel is about 4 mm. Slack undamped chains shake 2 to 8 mm.) A garment (1 to 1.4 m of cloth, which the body's idle
// sways a few centimetres): settled under a tenth of its peak, jitter at most 0.5 mm and 2 mm, a leg at most 25 mm into
// it (where the cloth is sewn on at the waist, for a few ticks); a robe's legs at most LEG_BAR_MM through it.
// CONTROLS, each of which must fail its check: "springs 0" (the old rig: every part carried by its bone; turn and
// settle), "collide 0" (the springs go through the body; clip; a beard never reaches the neck even so, reported),
// "soft 1" (every chain slack and undamped; settle and rest), "skirt 0" (a garment's chains on their own; clip), "shadow2" (a robe's
// two-sided shadows, zero bias and coarse weave; shade); for a robe the
// old rig must also fail legs. An old build (--models <its models dir>, its glb) is measured the same way.
//
//   node tests/emberthrone-hair.mjs run <cart dir> <out dir> [--video] [--gpu gl|webgpu] [--only wayfarer,warden,...] [--variants on,springs0,collide0,soft,skirt0] [--models <dir>]
//   node tests/emberthrone-hair.mjs measure <out dir> [--only figs] [--json]
import { writeFileSync, readFileSync, mkdirSync, existsSync, statSync, unlinkSync, openSync, readSync, closeSync, readdirSync, copyFileSync } from 'node:fs';
import { robeLegs, robeSail } from './lib/robe-legs.mjs';
import { writePng, cropRgb, montageRgb, readPng } from './lib/png.mjs';
import { join, resolve, dirname } from 'node:path';
import { spawnSync } from 'node:child_process';
const ROOT_DIR = resolve(new URL('..', import.meta.url).pathname);

export const FIGURES = { wayfarer: -1, warden: 1, lancer: 4, tidecaller: 6, emberking: 7 }; // game.h K_WARDEN, K_LANCER, K_TIDE, K_EMBER (-1: her own)
export const VARIANTS = { on: [], springs0: ['hair springs 0'], collide0: ['hair collide 0'], soft: ['hair soft 1'], skirt0: ['hair skirt 0'], shadow2: ['hair clothshadow -1', 'hair sunbias 0 0', 'hair relief 40'] };
const GARMENT = { lancer: 'Coat', tidecaller: 'Robe' }; // the figures whose garment swings (skirt0 runs only on them)
// the figures in a robe to the floor: their whole skeleton is kept every second tick (the run and the old rig) and their
// visible legs are measured against the cloth (lib/robe-legs.mjs) from their glb, copied into the run's directory
const ROBED = { tidecaller: 'tidecaller.glb' };
const LEG_VARIANTS = ['on', 'springs0'];

export function script() {
  const S = [];
  const add = (n, p = {}) => S.push([n, p]);
  add(20); add(2, { b: ['start'] }); add(18); add(2, { b: ['start'] }); add(8); add(60, { b: ['east'] }); // the title and the save slot; East held a second skips the guide's welcome (tale.c); 60: "from 3", the road
  add(120, { ly: -1 });                          // 110: run up the road
  add(120);                                      // 230: stop
  add(60, { ly: -1 });                           // 350: run
  for (let k = 1; k <= 6; k++) { const t = (k / 6) * Math.PI / 2; add(10, { lx: Math.sin(t), ly: -Math.cos(t) }); } // 410: turn right
  add(60, { lx: 1 });                            // 470: run right
  add(120);                                      // 530: stop
  add(60, { lx: -1 });                           // 650: turn about at a run
  add(120);                                      // 710: stop
  return S;
}
export const FRAMES = script().reduce((s, [n]) => s + n, 0); // 830
const REC_AT = 100, REC_N = FRAMES - REC_AT - 4;
export const TURNS = { right: [400, 540], about: [646, 716] };

function steps() {
  return script().map(([frames, p]) => {
    const port = {};
    for (const b of p.b || []) port[b] = true;
    if (p.lx || p.ly) port.axes = { lx: p.lx || 0, ly: p.ly || 0 };
    return { input: { ports: [port] }, frames };
  });
}

async function run(cartDir, out, { video = false, gpu = 'gl', only = null, variants = Object.keys(VARIANTS), models = null } = {}) {
  process.env.DESTRUCTO_CART_DIR = resolve(cartDir);
  const { openCart, call } = await import('./lib/romdev.mjs');
  for (const [fig, kind] of Object.entries(FIGURES)) {
    if (only && !only.includes(fig)) continue;
    for (const v of variants) {
      if (v === 'skirt0' && !GARMENT[fig]) continue;
      if (v === 'shadow2' && !ROBED[fig]) continue;
      const o = join(out, `${fig}-${v}`);
      mkdirSync(o, { recursive: true });
      const h = await openCart('emberthrone', { gpu, tag: `hair-${fig}-${v}` });
      try {
        const cmds = [{ frame: 60, command: 'from 3' }];
        if (kind >= 0) cmds.push({ frame: 62, command: `hair wear ${kind}` });
        VARIANTS[v].forEach((c, k) => cmds.push({ frame: 64 + k, command: c }));
        const poses = ROBED[fig] && (LEG_VARIANTS.includes(v) || v.startsWith('x-'));
        cmds.push({ frame: REC_AT, command: `hair rec ${REC_N} 0 ${poses ? 2 : 0}` });
        const dump = join(o, 'run.cwfd');
        // (a robed figure's own run and its shading control always keep their crops: the shade check reads them)
        const keep = (video && (v === 'on' || v.startsWith('x-'))) || (ROBED[fig] && (v === 'on' || v === 'shadow2'));
        await call('frame', { op: 'record', frames: FRAMES - 1, steps: steps(), commandsAt: cmds, path: dump, downscale: keep ? 1 : 8, maxSeconds: 1800 }, h.session, { timeoutMs: 2400000 });
        const info = await h.command('hair info');
        const rows = [];
        for (let k = 0; k < info.rows; k += 12) rows.push(...(await h.command(`hair get ${k} 12`)));
        writeFileSync(join(o, 'trace.json'), JSON.stringify({ figure: fig, variant: v, info, rows }));
        if (poses) {
          const b = await h.command('hair bones'), P = [];
          for (let k = 0; k < b.poses; k++) P.push(await h.command(`hair pose ${k}`));
          if (!P.length) throw new Error(`${o}: no poses recorded`);
          writeFileSync(join(o, 'poses.json'), JSON.stringify({ bones: b.bones, every: b.every, poses: P }));
          // the figure's glb as the cart was built with it (--models: another build's, for an old-build control)
          copyFileSync(join(models || resolve(new URL('..', import.meta.url).pathname, 'games/emberthrone/assets/models'), ROBED[fig]), join(o, 'robe.glb'));
        }
        console.log(`${o}: ${rows.length} rows, kind ${info.kind}, chains ${info.chains.map((c) => c.name).join(' ')}, resets ${info.resets}`);
        if (keep) crops(dump, o, !!GARMENT[fig]);
        if (existsSync(dump)) unlinkSync(dump);
      } finally { await h.close(); }
    }
  }
}

// native-scale crops round the player's head and shoulders (the camera keeps the figure in the middle of the frame,
// its head a little above the centre): every 2nd frame of each turn and each stop, a strip of each
export const MOMENTS = { turn: [404, 470], stop: [528, 592], about: [646, 700], stop2: [708, 770], rest: [790, 826] };
function crops(dump, out, body = false) {
  const fd = openSync(dump, 'r'), hd = Buffer.alloc(16);
  readSync(fd, hd, 0, 16, 0);
  const w = hd.readUInt32LE(4), hh = hd.readUInt32LE(8), fsz = w * hh * 3, n = Math.floor((statSync(dump).size - 16) / fsz);
  const buf = Buffer.alloc(fsz);
  mkdirSync(join(out, 'frames'), { recursive: true });
  // the head (240 x 240 at 1080p) and, for a figure with a garment, the whole body (480 x 640) (PNGs written here: the
  // GPU hosts have no ImageMagick)
  const crops = [['', Math.round(w * 0.125), Math.round(hh * 0.222), Math.round(w * 0.4375), Math.round(hh * 0.33)]];
  if (body) crops.push(['body-', Math.round(w * 0.25), Math.round(hh * 0.593), Math.round(w * 0.375), Math.round(hh * 0.3)]);
  for (const [tag, cw, ch, cx, cy] of crops)
    for (const [name, [a, b]] of Object.entries(MOMENTS)) {
      const list = [];
      for (let f = a; f < Math.min(b, n); f += 2) {
        readSync(fd, buf, 0, fsz, 16 + f * fsz);
        const im = cropRgb(buf, w, cx, cy, cw, ch);
        writePng(join(out, 'frames', `${tag}${name}-${String(f).padStart(4, '0')}.png`), cw, ch, im);
        list.push(im);
      }
      const m = montageRgb(list, cw, ch, tag ? 8 : 11);
      writePng(join(out, `strip-${tag}${name}.png`), m.w, m.h, m.rgb);
    }
  // one whole frame mid-turn (where the crops come from)
  readSync(fd, buf, 0, fsz, 16 + 440 * fsz);
  writePng(join(out, 'frame-0440.png'), w, hh, buf);
  closeSync(fd);
}

// ── measures ──
const mean = (a) => (a.length ? a.reduce((s, x) => s + x, 0) / a.length : 0);
export function parse(trace) {
  const n = trace.info.chains.length;
  return trace.rows.map((r) => {
    const o = { tick: r[0], state: r[1], speed: r[2], yaw: r[3], hyaw: r[4], at: [r[5], r[6], r[7]], us: r[8], lag: [], depth: [], rigid: [], deep: [] };
    for (let c = 0; c < n; c++) { const k = 9 + c * 6; o.lag.push([r[k], r[k + 1], r[k + 2]]); o.depth.push(r[k + 3]); o.rigid.push(r[k + 4]); o.deep.push(r[k + 5]); }
    o.head = r.length >= 12 + n * 6 ? [r[9 + n * 6], r[10 + n * 6], r[11 + n * 6]] : null; // the head's joint in the model (after the chains)
    return o;
  });
}
// a robed figure's legs against its cloth (lib/robe-legs.mjs): how far any visible vertex of the legs (the outfit's
// and the skin's) lies outside the robe's outer surface, on a level line from the hips' joint out through it, over every
// recorded pose (the figure's own metres). A leg in the robe's front opening, or below its hem, crosses no cloth and is
// not counted. Bar: LEG_BAR_MM at most, the same 25 mm a garment may come into the leg capsules (the thigh against the
// cloth below the waist, where a raised knee meets it at a stand on a stair)
export const LEG_BAR_MM = 25;
function legs(m, dir) {
  const pj = join(dir, 'poses.json'), gl = join(dir, 'robe.glb');
  if (!existsSync(pj) || !existsSync(gl)) { m.legs = null; m.checks.legs = false; m.pass = false; return; }
  const P = JSON.parse(readFileSync(pj, 'utf8')), r = robeLegs(gl, P);
  const seg = (a, b) => r.perTick.filter((x) => x[0] >= a && x[0] < b).reduce((mx, x) => Math.max(mx, x[1]), 0);
  m.legs = { max_mm: r.max_mm, p99_mm: r.p99_mm, at: r.at, poses: r.ticks, verts: r.verts, by_moment: { run: seg(0, 230), stop: seg(230, 350), turn: seg(350, 530), stop2: seg(530, 650), about: seg(650, 710), stop3: seg(710, 9999) } };
  m.checks.legs = r.ticks > 100 && r.verts > 0 && r.max_mm <= LEG_BAR_MM;
  // the hem (lib/robe-legs.mjs robeSail): how high it rises toward the hips, as a share of the robe's length; and the
  // same poses through the robe as SAIL_REV weighted it (its front panels carried rigidly by the thighs from the hips to
  // the hem), the control, which must fail it: a raised thigh stood its hem out level with the hips, a stiff sail
  const sail = (glb) => {
    const x = robeSail(glb, P), sg = (a, b) => Math.max(0, ...x.perTick.filter((t) => t[0] >= a && t[0] < b).map((t) => t[1]));
    return { max_rise: x.max_rise, at: x.at, max_reach_m: x.max_reach_m, about: sg(650, 710), stop3: sg(710, 9999) };
  };
  m.sail = sail(gl);
  m.checks.sail = m.sail.max_rise <= SAIL_BAR;
  if (m.variant === 'on') { const old = sailControlGlb(); m.sail_control = old ? sail(old) : null; }
  m.pass = Object.values(m.checks).every(Boolean);
}
// the robe's shading as drawn (the body's native-scale crops of every moment): on the lit cloth (luma 80 or more of 255,
// at least 3 px inside the robe's violet all round) the share of pixels whose luma steps against its four neighbours
// (|4 L - their sum|) by 12 or more. This catches both shadow acne and an overstrong normal map.
// In the shaded part of the current route, casting both sides with zero bias alone barely changes
// this share. Keep those settings and also amplify the skirt slopes by roughly the inverse of
// the source normal's original Z length (0.28) times the new XY attenuation (0.085).
export const SHADE_BAR = 21;
function robeShade(dir) {
  const fr = join(dir, 'frames');
  if (!existsSync(fr)) throw Error('Missing robe crops in ' + dir);
  let n = 0, hi = 0, crops = 0;
  for (const f of readdirSync(fr).filter((x) => x.startsWith('body-')).sort()) {
    const { w, h, rgb } = readPng(join(fr, f)), L = new Float32Array(w * h), M = new Uint8Array(w * h);
    for (let i = 0; i < w * h; i++) {
      const r = rgb[i * 3], g = rgb[i * 3 + 1], bl = rgb[i * 3 + 2];
      L[i] = 0.2126 * r + 0.7152 * g + 0.0722 * bl;
      M[i] = bl > g + 25 && r > g + 5 ? 1 : 0; // the robe's violet
    }
    for (let y = 3; y < h - 3; y++)
      for (let x = 3; x < w - 3; x++) {
        const i = y * w + x;
        if (!M[i] || L[i] < 80) continue;
        let inside = true;
        for (let dy = -3; dy <= 3 && inside; dy++) for (let dx = -3; dx <= 3; dx++) if (!M[i + dy * w + dx]) { inside = false; break; }
        if (!inside) continue;
        n++;
        if (Math.abs(4 * L[i] - L[i - 1] - L[i + 1] - L[i - w] - L[i + w]) >= 12) hi++;
      }
    crops++;
  }
  const expected = Object.values(MOMENTS).reduce((sum, [a,b]) => sum + Math.ceil((b-a)/2), 0);
  if (crops !== expected || !n) throw Error('Incomplete robe crops or no lit cloth in ' + dir);
  return { crops, robe_px: n, streak_share: +((100 * hi) / n).toFixed(2) };
}
// the hem rises at most this share of the way from the floor to the hips (cloth swung out on a turn at a run lifts it
// part of the way, the back panels about 0.6; SAIL_REV's thigh-carried front panels 1.8, past the hips)
export const SAIL_BAR = 0.75;
const SAIL_REV = 'v0.63.0';
// the robe as SAIL_REV built it, from git, kept under build/controls/: a tree synced to another machine without its
// .git (a remote test lane) gets build/ and so the glb, once a checkout has made it (a run in a checkout makes it
// first, or: node tests/emberthrone-hair.mjs control-glb)
function sailControlGlb() {
  const out = join(ROOT_DIR, 'build', 'controls', `robe-${SAIL_REV}.glb`);
  if (existsSync(out)) return out;
  const r = spawnSync('git', ['-C', ROOT_DIR, 'show', `${SAIL_REV}:games/emberthrone/assets/models/tidecaller.glb`], { maxBuffer: 1 << 26 });
  if (r.status !== 0 || !r.stdout.length) return null;
  mkdirSync(dirname(out), { recursive: true });
  writeFileSync(out, r.stdout);
  return out;
}

export function measure(trace) {
  const all = parse(trace), chains = trace.info.chains;
  const groups = [...new Set(chains.map((c) => c.group))];
  const at = (tick) => all.findIndex((r) => r.tick >= tick);
  // the head's turn rate (rad/tick)
  const turnRate = all.map((r, i) => { if (!i) return 0; let d = r.hyaw - all[i - 1].hyaw; while (d > Math.PI) d -= 2 * Math.PI; while (d < -Math.PI) d += 2 * Math.PI; return Math.abs(d); });
  const G = {};
  for (const g of groups) {
    const idx = chains.map((c, i) => (c.group === g ? i : -1)).filter((i) => i >= 0), n = idx.length;
    const short = chains[idx[0]].bones <= 2; // the locks and the beards: short chains, small swings
    const garment = g === 'Robe' || g === 'Coat'; // a garment: a long cloth that the body's idle sways a few centimetres
    const R = all.map((r) => ({ ...r, lag: idx.map((i) => r.lag[i]), depth: idx.map((i) => r.depth[i]), rigid: idx.map((i) => r.rigid[i]), deep: idx.map((i) => r.deep[i]) }));
    // where each tip hangs at rest: its lag over the last half second of the run (the last stand)
    const rest = Array.from({ length: n }, (_, c) => [0, 1, 2].map((x) => mean(R.slice(-30).map((r) => r.lag[c][x]))));
    const S = R.map((r) => Math.max(...r.lag.map((l, c) => Math.hypot(l[0] - rest[c][0], l[1] - rest[c][1], l[2] - rest[c][2]))));
    const turns = {};
    for (const [name, [a, b]] of Object.entries(TURNS)) {
      const i0 = at(a), i1 = Math.min(R.length, at(b) < 0 ? R.length : at(b));
      if (i0 < 0) { turns[name] = null; continue; }
      let pk = 0;
      for (let i = i0; i < i1; i++) pk = Math.max(pk, S[i]);
      // how far the swing trails the head's turn: the shift (0 to 30 ticks) at which the swing's rise follows the turn
      // rate best (their correlation); a part carried by the head moves with it, at no shift
      const rise = S.map((x, i) => (i ? Math.max(0, x - S[i - 1]) : 0));
      let best = -2, lagT = 0;
      for (let d = 0; d <= 30; d++) {
        const a2 = [], b2 = [];
        for (let i = i0; i < i1 && i + d < R.length; i++) a2.push(turnRate[i]), b2.push(rise[i + d]);
        const ma = mean(a2), mb = mean(b2);
        let num = 0, da = 0, db = 0;
        for (let k = 0; k < a2.length; k++) num += (a2[k] - ma) * (b2[k] - mb), da += (a2[k] - ma) ** 2, db += (b2[k] - mb) ** 2;
        const c = da && db ? num / Math.sqrt(da * db) : -1;
        if (c > best) best = c, lagT = d;
      }
      turns[name] = { swing_mm: +(pk * 1000).toFixed(1), lag_ticks: lagT, corr: +best.toFixed(2) };
    }
    const stops = [];
    for (let i = 1; i < R.length; i++) {
      if (!(R[i - 1].speed > 2 && R[i].speed < 0.35)) continue;
      if (stops.length && R[i].tick - stops[stops.length - 1].tick < 120) continue;
      // the stand: two seconds, or up to 8 ticks before the figure moves off again (the clips lean into a start a few
      // ticks before the place moves)
      let end = Math.min(R.length, i + 120);
      for (let k = i + 1; k < Math.min(R.length, end + 8); k++) if (R[k].speed > 0.35) { end = Math.min(end, Math.max(i + 1, k - 8)); break; }
      // where the tips hang in this stand: their mean over its last second (the stand's own idle moves the body a
      // little, and the parts with it)
      const L = R.slice(i + 60, end);
      const hang = Array.from({ length: n }, (_, c) => [0, 1, 2].map((x) => mean(L.map((r) => r.lag[c][x]))));
      const sw = (r) => Math.max(...r.lag.map((l, c) => Math.hypot(l[0] - hang[c][0], l[1] - hang[c][1], l[2] - hang[c][2])));
      let pk = 0, settled = null;
      for (let k = i; k < end; k++) pk = Math.max(pk, sw(R[k]));
      // settled: from then on the swing stays under a fifth of its peak and under 2 cm (a garment: under a tenth)
      const bar = garment ? pk / 10 : Math.min(0.02, pk / 5);
      for (let k = i; k < end; k++) if (R.slice(k, end).every((r) => sw(r) <= bar)) { settled = R[k].tick - R[i].tick; break; }
      // at rest (the last second of the stand): jitter, what is left of each tip's motion after a 5-tick running mean
      // (the idle's slow sway passes through it; a tick-to-tick shake does not), its root mean square and its largest
      const J = [];
      for (let k = 2; k < L.length - 2; k++) for (let c = 0; c < n; c++) J.push(Math.hypot(...[0, 1, 2].map((x) => L[k].lag[c][x] - mean(L.slice(k - 2, k + 3).map((r) => r.lag[c][x])))));
      // the figure's own idle at the same stand: the head joint's motion in the model through the same filter (the clips
      // are keyed at 30 Hz and played linearly, so the whole body moves in straight pieces two ticks long: about 0.3 mm
      // root mean square at the head; the hair hangs from it)
      const HJ = [];
      for (let k = 2; k < L.length - 2; k++) if (L[k].head) HJ.push(Math.hypot(...[0, 1, 2].map((x) => L[k].head[x] - mean(L.slice(k - 2, k + 3).map((r) => r.head[x])))));
      const idle = HJ.length ? Math.sqrt(mean(HJ.map((x) => x * x))) * 1000 : null;
      stops.push({ tick: R[i].tick, idle_jitter_mm: idle === null ? null : +idle.toFixed(4), swing_mm: +(pk * 1000).toFixed(1), settle_ticks: settled, rest_jitter_max_mm: +(Math.max(0, ...J) * 1000).toFixed(3), rest_jitter_mm: +(Math.sqrt(mean(J.map((x) => x * x))) * 1000).toFixed(4), rest_ticks: L.length });
    }
    let clip = -1, clipAt = null, rigid = -1;
    R.forEach((r) => r.depth.forEach((d, c) => { if (d > clip) clip = d, clipAt = { tick: r.tick, chain: chains[idx[c]].name, shape: trace.info.shapes?.[Math.floor(r.deep[c] / 10)], point: r.deep[c] % 10 }; }));
    R.forEach((r) => r.rigid.forEach((d) => { rigid = Math.max(rigid, d); })); // the old rig's parts (carried by their bone) over the same run
    const tb = short ? 6 : 10, sb = short ? 3 : 5;
    const m = { group: g, chains: n, turns, stops, clip_mm: +(clip * 1000).toFixed(1), clip_at: clipAt, old_rig_clip_mm: +(rigid * 1000).toFixed(1) };
    const T = Object.values(turns);
    m.checks = {
      turn: T.length === 2 && T.every((t) => t && t.swing_mm >= tb),
      settle: stops.length >= 3 && stops.every((s) => s.swing_mm >= sb && s.settle_ticks !== null && s.settle_ticks <= 60),
      rest: stops.length >= 3 && stops.every((s) => s.rest_ticks >= 50 && s.rest_jitter_max_mm <= (garment ? 2 : 0.3) && s.rest_jitter_mm <= (garment ? 0.5 : Math.max(0.1, s.idle_jitter_mm ?? 0))),
      clip: m.clip_mm <= (garment ? 25 : 1),
    };
    m.pass = Object.values(m.checks).every(Boolean);
    G[g] = m;
  }
  const checks = {};
  for (const k of ['turn', 'settle', 'rest', 'clip']) checks[k] = Object.values(G).every((m) => m.checks[k]);
  // the cost: the figure's skeleton modifiers a tick (the feet, the look and the springs; host clock), its mean and 95th
  const us = all.map((r) => r.us).filter((x) => x > 0).sort((a, b) => a - b);
  return { figure: trace.figure, variant: trace.variant, rows: all.length, chains: chains.length, modifier_us: { mean: +mean(us).toFixed(1), p95: us.length ? us[Math.floor(us.length * 0.95)] : null }, groups: G, checks, pass: Object.values(checks).every(Boolean) };
}

const [mode, ...args] = process.argv.slice(2);
const opt = (k) => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : null; };
const only = args.includes('--only') ? (opt('--only') || '').split(',') : null;
if (only && only.some(f => !Object.hasOwn(FIGURES, f))) {
  console.error('Expected --only followed by names from ' + Object.keys(FIGURES).join(','));
  process.exit(2);
}
if (mode === 'control-glb') {
  const g = sailControlGlb();
  console.log(g ? `ok   ${g}` : `FAIL no ${SAIL_REV} in git here: the sail control's glb (git show ${SAIL_REV}:games/emberthrone/assets/models/tidecaller.glb)`);
  process.exit(g ? 0 : 1);
} else if (mode === 'run') {
  sailControlGlb(); /* while git is at hand */
  // --try name=cmd|cmd,... : variants of a development run ('x-<name>', poses kept like the robe's own run)
  for (const t of (opt('--try') || '').split(',').filter(Boolean)) { const [n, c] = t.split('='); VARIANTS['x-' + n] = c.split('|'); }
  await run(args[0], resolve(args[1]), { video: args.includes('--video'), gpu: opt('--gpu') || 'gl', only, variants: opt('--variants') ? opt('--variants').split(',') : Object.keys(VARIANTS), models: opt('--models') ? resolve(opt('--models')) : null });
} else if (mode === 'measure') {
  const dir = args[0];
  const figures = only || Object.keys(FIGURES);
  const runs = readdirSync(dir).filter((d) => (!only || only.some(f => d.startsWith(f + '-'))) && existsSync(join(dir, d, 'trace.json'))).sort();
  const res = runs.map((d) => {
    const m = measure(JSON.parse(readFileSync(join(dir, d, 'trace.json'), 'utf8')));
    if (ROBED[m.figure] && (LEG_VARIANTS.includes(m.variant) || m.variant.startsWith('x-'))) legs(m, join(dir, d));
    if (ROBED[m.figure] && (m.variant === 'on' || m.variant === 'shadow2' || m.variant.startsWith('x-'))) {
      m.shade = robeShade(join(dir, d));
      if (m.shade) { m.checks.shade = m.shade.streak_share <= SHADE_BAR; m.pass = Object.values(m.checks).every(Boolean); }
    }
    return m;
  });
  if (args.includes('--json')) console.log(JSON.stringify(res, null, 1));
  let ok = true;
  for (const m of res) {
    console.log(`${(m.figure + ' ' + m.variant).padEnd(22)} ${m.pass ? 'PASS' : 'FAIL'} ${JSON.stringify(m.checks)}  modifiers ${m.modifier_us.mean} us (p95 ${m.modifier_us.p95}), ${m.chains} chains`);
    if (m.legs !== undefined) console.log(`    legs   ${m.legs ? `outside the robe at most ${m.legs.max_mm}mm (p99 ${m.legs.p99_mm}) ${JSON.stringify(m.legs.by_moment)} at ${JSON.stringify(m.legs.at)}, ${m.legs.verts} verts x ${m.legs.poses} poses` : 'no poses or glb recorded'}`);
    const sl = (x) => `hem rises at most ${x.max_rise} of the way to the hips (at ${JSON.stringify(x.at)}; the turn about ${x.about}, the stand after it ${x.stop3}), reaches ${x.max_reach_m} m out`;
    if (m.shade) console.log(`    shade  the lit cloth stippled on ${m.shade.streak_share}% of ${m.shade.robe_px} px over ${m.shade.crops} crops (bar ${SHADE_BAR}%)`);
    if (m.sail) console.log(`    sail   ${sl(m.sail)} (bar ${SAIL_BAR})`);
    if (m.sail_control !== undefined) {
      console.log(`    sail   control, the robe as ${SAIL_REV} weighted it on the same poses: ${m.sail_control ? sl(m.sail_control) : `its glb not found (build/controls; node tests/emberthrone-hair.mjs control-glb in a checkout)`}`);
      if (!m.sail_control || m.sail_control.max_rise <= SAIL_BAR) { ok = false; console.log(`  ${m.figure} ${m.variant}: the sail control passed or is missing (it must fail)`); }
    }
    for (const g of Object.values(m.groups)) {
      const t = Object.entries(g.turns).map(([k, x]) => (x ? `${k} ${x.swing_mm}mm +${x.lag_ticks}t (r ${x.corr})` : `${k} -`)).join(', ');
      const s = g.stops.map((x) => `${x.swing_mm}mm/${x.settle_ticks ?? 'never'}t jitter ${x.rest_jitter_mm}/${x.rest_jitter_max_mm}mm (idle ${x.idle_jitter_mm ?? '-'})`).join(', ');
      console.log(`    ${g.group.padEnd(6)} ${g.pass ? 'pass' : 'FAIL'}  turn ${t} | stops ${s} | clip ${g.clip_mm}mm${g.clip_at ? ` (${g.clip_at.chain} in ${g.clip_at.shape} t${g.clip_at.tick})` : ''}, old rig ${g.old_rig_clip_mm}mm`);
    }
    // a control fails its own check (listed below); 'on' passes every check
    if (m.variant === 'on' && !m.pass) { ok = false; console.log('  FAILED'); }
  }
  // every selected figure's run and its controls must all be there (a run cut short leaves none of its trace)
  for (const f of figures) for (const v of Object.keys(VARIANTS)) {
    if (v === 'skirt0' && !GARMENT[f]) continue;
    if (v === 'shadow2' && !ROBED[f]) continue;
    if (!res.some((m) => m.figure === f && m.variant === v)) { ok = false; console.log(`  ${f} ${v}: missing (run it)`); }
  }
  // each control must fail the check it is the control of
  const by = (f, v) => res.find((m) => m.figure === f && m.variant === v);
  for (const f of figures) {
    const c = [['springs0', ['turn', 'settle', 'legs']], ['collide0', ['clip']], ['soft', ['settle', 'rest']], ['skirt0', ['clip']], ['shadow2', ['shade']]];
    for (const [v, ks] of c) {
      const m = by(f, v);
      if (!m) continue;
      for (const k of ks) {
        if (!m.checks[k]) continue;
        // a beard never reaches the neck, even without collisions: its clip check has nothing to stop (reported, not a failure)
        if (k === 'clip' && Object.values(m.groups).every((g) => g.group === 'Beard')) { console.log(`  ${f} ${v}: clip ${Object.values(m.groups)[0].clip_mm} mm without collisions (the beard never reaches the neck)`); continue; }
        ok = false; console.log(`  ${f} ${v}: ${k} passed (its control must fail)`);
      }
    }
  }
  process.exit(ok ? 0 : 1);
} else {
  console.error('usage: emberthrone-hair.mjs run <cart dir> <out dir> [--video] [--gpu gl|webgpu] [--only figs] [--variants list] | measure <out dir> [--only figs] [--json] | control-glb');
  process.exit(2);
}
