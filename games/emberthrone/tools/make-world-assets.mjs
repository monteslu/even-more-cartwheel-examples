// Generates the world's textures and props into assets/ (the terrain's layers: make-ground.mjs): the iron and metal
// materials, and the props as textured glb (the held weapons, keys, the heart vessel, chests, shrines, the other regions'
// trees, crystals, the tonic flask, the cloud layer). Every pixel and vertex is made here by our own code. The brazier and
// the pillar are generated meshes instead (tools/make-ai-props.sh); the rocks, the oaks and birches, the barrel, crate,
// sacks and cart and the building materials come from the Quaternius kits (tools/make-stylized.mjs). Run:
//   node games/emberthrone/tools/make-world-assets.mjs [textures] [props] [chest] [shrine]
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { mkdirSync, writeFileSync } from 'node:fs';
import { Glb } from './chars/gltf-writer.mjs';
import { Mesher } from './chars/mesher.mjs';
import { clamp, lerp, smooth, hash2, fbm, cells, save, writeSet } from './chars/texlib.mjs';
import { bake, brick, slabs, planks, plate, metalTex } from './chars/make-textures.mjs';

const ROOT = join(dirname(fileURLToPath(import.meta.url)), '..', 'assets');
const TEX = join(ROOT, 'textures'), MOD = join(ROOT, 'models');
mkdirSync(MOD, { recursive: true });
const only = process.argv.slice(2);
const want = (k) => !only.length || only.includes(k);

// (the terrain's eight layers are CC0 photo scans, graded and packed by make-ground.mjs)

// weathering over any surface: moss in the joints and in patches, damp stains running down, chipped corners
function weather(px, seed, moss = 0.5) {
  return (u, v, o) => {
    px(u, v, o);
    const m = smooth(0.52, 0.72, fbm(u, v, 5, 4, seed)) * moss + (o.h < 0.25 ? 0.35 * moss : 0) * smooth(0.4, 0.7, fbm(u, v, 12, 3, seed + 1));
    const stain = smooth(0.55, 0.8, fbm(u * 3, v * 0.4, 4, 3, seed + 2)) * 0.3;
    const g = fbm(u, v, 30, 3, seed + 3);
    o.r = lerp(o.r, 0.24 + 0.1 * g, m) * (1 - stain); o.g = lerp(o.g, 0.4 + 0.14 * g, m) * (1 - stain); o.b = lerp(o.b, 0.12 + 0.06 * g, m) * (1 - stain * 0.8);
    o.h += m * 0.15 * g; o.ro = Math.min(1, o.ro + m * 0.1);
  };
}
// ── building materials (texture sets: _c, _n, _orm) ─────────────────────
// (stone, stone_red, marble, flag, wood and slate are the village kit's painted sets, made by make-stylized.mjs; these two
// stay generated)
const SETS = {
  iron: () => [bake(512, plate({ color: [0.26, 0.27, 0.3], seed: 106, rust: 0.25, diamonds: 0, panels: 2 })), 2.0],
  metal: () => [bake(256, metalTex({ seed: 107, rust: 0.05 })), 1.5],
};

// ── props ───────────────────────────────────────────────────────────────
const DEFS = {
  cedar: { set: 'cedar', metal: 0, rough: .81 },
  shrine_slate: { set: 'slate_vein', metal: 0 },
  electrum: { set: 'metal', tint: [.63,.32,.125], rough: .72, metal: .74, emissive: [.029,.013,.004] },
  shrine_glass: { set: null, tint: [.015,.14,.145], rough: .41, emissive: [.017,.23,.19] },
  stone: { set: 'stone' }, stone_red: { set: 'stone_red' }, marble: { set: 'marble' }, flag: { set: 'flag' }, wood: { set: 'wood' }, iron: { set: 'iron', rough: 0.7 },
  steel: { set: 'metal', tint: [0.86, 0.88, 0.92], rough: 0.25, metal: 1 }, bronze: { set: 'metal', tint: [0.8, 0.52, 0.24], rough: 0.35, metal: 1 },
  gold: { set: 'metal', tint: [1.0, 0.76, 0.3], rough: 0.25, metal: 1, emissive: [0.12, 0.08, 0.02] },
  leather: { set: null, tint: [0.3, 0.16, 0.08], rough: 0.7, metal: 0 }, cloth_red: { set: null, tint: [0.7, 0.08, 0.1], rough: 0.95, metal: 0 },
  bark: { set: 'wood', tint: [0.55, 0.42, 0.34], rough: 0.95 },
  leaf: { set: null, tint: [0.2, 0.52, 0.12], rough: 0.85, metal: 0 }, leaf_gold: { set: null, tint: [0.85, 0.6, 0.12], rough: 0.85, metal: 0 },
  leaf_teal: { set: null, tint: [0.1, 0.45, 0.4], rough: 0.85, metal: 0 }, pine: { set: null, tint: [0.08, 0.3, 0.16], rough: 0.9, metal: 0 },
  rock: { set: 'flag', tint: [0.72, 0.68, 0.74], rough: 0.9 },
  heart: { set: null, tint: [1.0, 0.2, 0.32], rough: 0.15, metal: 0, emissive: [2.2, 0.3, 0.5] },
  glow_cyan: { set: null, tint: [0.3, 0.85, 1.0], rough: 0.2, metal: 0, emissive: [0.35, 1.1, 1.3] },
  glow_amber: { set: null, tint: [1.0, 0.7, 0.3], rough: 0.3, metal: 0, emissive: [4, 2.2, 0.5] },
  glow_violet: { set: null, tint: [0.7, 0.4, 1.0], rough: 0.2, metal: 0, emissive: [2.2, 0.9, 4.0] },
  ember: { set: null, tint: [1.0, 0.45, 0.1], rough: 0.5, metal: 0, emissive: [6, 2.2, 0.4] },
  cloth_sack: { set: null, tint: [0.62, 0.52, 0.36], rough: 1, metal: 0 },
  glass: { set: null, tint: [0.45, 0.9, 0.5], rough: 0.05, metal: 0, emissive: [0.4, 1.6, 0.6] },
};
class Mats {
  constructor(glb) { this.glb = glb; this.idx = {}; }
  get(n) { if (this.idx[n] === undefined) { const d = DEFS[n]; if (!d) throw new Error('no material ' + n); this.idx[n] = this.glb.pbr(n, n === 'shrine_slate' ? shrineMaps : n === 'cedar' ? chestMaps : TEX, d.set, d); } return this.idx[n]; }
}
function writeProp(name, fn) {
  const glb = new Glb(), M = new Mats(glb), m = new Mesher();
  fn(m);
  const mi = {};
  for (const k of m.groups.keys()) mi[k] = M.get(k);
  glb.sceneNodes.push(glb.node({ name, mesh: glb.mesh(name, m.prims(mi)) }));
  glb.write(join(MOD, name + '.glb'));
  console.log('prop', name);
}
/** a turned shape along y: profile [[y, r], ...] */
function lathe(m, mat, prof, o = {}) {
  const n = o.n ?? 16, c = o.c ?? [0, 0, 0];
  for (let i = 0; i + 1 < prof.length; i++) {
    const [y0, r0] = prof[i], [y1, r1] = prof[i + 1];
    if (y1 - y0 < 1e-5) continue;
    m.cyl(mat, [c[0], c[1] + (y0 + y1) / 2, c[2]], r0, y1 - y0, { r1, n, uv: o.uv ?? 0.3, caps: false });
  }
  const [yb, rb] = prof[0], [yt, rt] = prof[prof.length - 1];
  if (rb > 0) m.cyl(mat, [c[0], c[1] + yb - 0.0005, c[2]], rb, 0.001, { n, uv: o.uv ?? 0.3 });
  if (rt > 0) m.cyl(mat, [c[0], c[1] + yt + 0.0005, c[2]], rt, 0.001, { n, uv: o.uv ?? 0.3 });
}
/** a lumpy ball (foliage, boulders): an icosphere-like lat/long ball with noise on the radius, flat shaded per quad */
function blob(m, mat, c, r, o = {}) {
  const nu = o.nu ?? 10, nv = o.nv ?? 7, seed = o.seed ?? 1, sy = o.sy ?? 1, rough = o.rough ?? 0.22, flat = o.flat ?? 0;
  const P = (i, j) => {
    const a = (i / nu) * Math.PI * 2, b = (j / nv) * Math.PI - Math.PI / 2;
    const k = 1 + rough * (hash2(i % nu, j, seed) - 0.5) * 2 * (j === 0 || j === nv ? 0 : 1);
    let y = Math.sin(b) * r * k * sy;
    if (flat && y < -r * flat) y = -r * flat;
    return [c[0] + Math.cos(a) * Math.cos(b) * r * k, c[1] + y, c[2] + Math.sin(a) * Math.cos(b) * r * k];
  };
  for (let j = 0; j < nv; j++) for (let i = 0; i < nu; i++) {
    const a = P(i, j), b = P(i + 1, j), cc = P(i + 1, j + 1), d = P(i, j + 1);
    const e1 = [b[0] - a[0], b[1] - a[1], b[2] - a[2]], e2 = [d[0] - a[0], d[1] - a[1], d[2] - a[2]];
    let n = [e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]];
    const mid = [(a[0] + cc[0]) / 2 - c[0], (a[1] + cc[1]) / 2 - c[1], (a[2] + cc[2]) / 2 - c[2]];
    if (n[0] * mid[0] + n[1] * mid[1] + n[2] * mid[2] < 0) n = n.map((x) => -x);
    const l = Math.hypot(...n) || 1; n = n.map((x) => x / l);
    const uv = (p) => [(p[0] + p[2]) / 1.5, p[1] / 1.5];
    m.quad(mat, a, b, cc, d, n, uv(a), uv(b), uv(cc), uv(d));
  }
}
// held weapons: modelled along +z from the grip at the origin (the hand closes round the origin; the blade or head out
// along +z), so the game hangs them on HandR as they are
function sword(m) {
  m.cyl('leather', [0, 0, 0.0], 0.018, 0.2, { axis: 'z', n: 10, uv: 0.2 });
  m.cyl('gold', [0, 0, -0.11], 0.03, 0.03, { axis: 'z', n: 10, uv: 0.2 });
  m.box('gold', [0, 0, 0.11], [0.2, 0.035, 0.035], { uv: 0.2 });
  m.box('steel', [0, 0, 0.55], [0.065, 0.012, 0.82], { uv: 0.3 });
  m.box('steel', [0, 0, 0.55], [0.02, 0.022, 0.82], { uv: 0.3 }); // the fuller ridge
  m.cyl('steel', [0, 0, 1.0], 0.034, 0.1, { axis: 'z', r1: 0.002, n: 4, uv: 0.2 });
}
function maul(m) { // the stonebreaker: a long haft and a heavy forged head, an eight-sided iron drum with chamfered faces, bronze bands and a socket
  m.cyl('wood', [0, 0, 0.33], 0.026, 1.16, { axis: 'z', n: 10, uv: 0.4 });
  m.cyl('leather', [0, 0, -0.05], 0.031, 0.3, { axis: 'z', n: 10, uv: 0.3 });
  m.cyl('iron', [0, 0, -0.21], 0.036, 0.03, { axis: 'z', n: 10, uv: 0.2 }); // the pommel ring
  m.cyl('iron', [0, 0, 0.88], 0.105, 0.3, { axis: 'x', n: 8, uv: 0.3 }); // the drum
  for (const sx of [-1, 1]) {
    m.cyl('iron', [sx * 0.175, 0, 0.88], sx > 0 ? 0.105 : 0.08, 0.05, { axis: 'x', n: 8, uv: 0.3, r1: sx > 0 ? 0.08 : 0.105 }); // the chamfer to each striking face
    m.cyl('bronze', [sx * 0.1, 0, 0.88], 0.113, 0.035, { axis: 'x', n: 8, uv: 0.2 }); // the bands
    m.cyl('steel', [sx * 0.203, 0, 0.88], 0.074, 0.008, { axis: 'x', n: 8, uv: 0.2 }); // the worn bright striking face
  }
  m.cyl('bronze', [0, 0, 0.765], 0.042, 0.07, { axis: 'z', n: 10, uv: 0.2, r1: 0.05 }); // the socket under the head
  m.cyl('bronze', [0, 0, 0.995], 0.03, 0.04, { axis: 'z', n: 8, uv: 0.2, r1: 0.012 }); // the haft's cap through the top
}
function cleaver(m) {
  m.cyl('wood', [0, 0, 0.05], 0.02, 0.28, { axis: 'z', n: 8, uv: 0.3 });
  m.box('iron', [0, 0.06, 0.42], [0.03, 0.2, 0.5], { uv: 0.3 });
  m.box('steel', [0, -0.045, 0.42], [0.012, 0.02, 0.5], { uv: 0.3 });
}
function spear(m) {
  m.cyl('wood', [0, 0, 0.45], 0.02, 2.0, { axis: 'z', n: 8, uv: 0.4 });
  m.box('gold', [0, 0, 1.43], [0.06, 0.06, 0.06], { uv: 0.3 });
  m.box('steel', [0, 0, 1.6], [0.07, 0.012, 0.3], { uv: 0.3 });
  m.cyl('steel', [0, 0, 1.79], 0.035, 0.1, { axis: 'z', r1: 0.002, n: 4, uv: 0.2 });
}
function bigaxe(m) { // the bosses' weapon: a broad crescent on a long haft
  m.cyl('iron', [0, 0, 0.45], 0.035, 1.5, { axis: 'z', n: 10, uv: 0.4 });
  for (let i = 0; i < 7; i++) { const a = (i / 6 - 0.5) * 1.6, r = 0.32; m.box('steel', [0, Math.cos(a) * r - 0.12, 1.05 + Math.sin(a) * r], [0.03, 0.12, 0.16], { uv: 0.3 }); }
  m.box('iron', [0, 0.05, 1.05], [0.06, 0.22, 0.18], { uv: 0.3 });
}
// pickups: base at the origin, up +y
function key(m, mat) {
  return () => {
    m.cyl(mat, [0, 0.4, 0], 0.09, 0.03, { axis: 'z', n: 16, uv: 0.2 });
    m.cyl(mat, [0, 0.4, 0.02], 0.05, 0.035, { axis: 'z', n: 16, uv: 0.2 });
    m.box(mat, [0, 0.19, 0], [0.035, 0.32, 0.03], { uv: 0.2 });
    m.box(mat, [0.045, 0.07, 0], [0.06, 0.03, 0.03], { uv: 0.2 }); m.box(mat, [0.045, 0.13, 0], [0.05, 0.03, 0.03], { uv: 0.2 });
  };
}
function heart(m) { // a heart-shaped crystal: two lobes and a point, glowing rose
  blob(m, 'heart', [-0.11, 0.42, 0], 0.15, { nu: 10, nv: 7, rough: 0.05, seed: 3 });
  blob(m, 'heart', [0.11, 0.42, 0], 0.15, { nu: 10, nv: 7, rough: 0.05, seed: 4 });
  m.cyl('heart', [0, 0.27, 0], 0.22, 0.26, { r1: 0.24, n: 10, uv: 0.3 });
  m.cyl('heart', [0, 0.1, 0], 0.005, 0.1, { r1: 0.22, n: 10, uv: 0.3 });
}
function charm(m) { // the stamina charm: a gold ring round a cyan stone
  m.cyl('gold', [0, 0.35, 0], 0.16, 0.05, { axis: 'z', n: 18, uv: 0.2 });
  blob(m, 'glow_cyan', [0, 0.35, 0.0], 0.11, { nu: 8, nv: 6, rough: 0.05, seed: 5 });
}
function tonic(m) { // the flask: a round glass belly, a cork, a strap
  lathe(m, 'glass', [[0, 0.0], [0.02, 0.09], [0.1, 0.12], [0.18, 0.1], [0.24, 0.04], [0.3, 0.035]], { n: 14 });
  m.cyl('wood', [0, 0.32, 0], 0.03, 0.05, { n: 10, uv: 0.2 });
}
// Keep the footprint and the hinge at y=.6, z=-.31 in sync with chest_at.
// Repeat the rosette on both faces so it reads from either approach.
function chest(m) {
  m.box('iron', [0,.058,0], [1.025,.116,.652], {uv:.47});
  m.box('iron', [0,.127,0], [.94,.035,.56], {uv:.8});
  for (const s of [-1,1]) {
    for (let i=0; i<3; i++) {
      const y=.19+i*.159;
      m.box('cedar',[0,y,s*.275],[.996,.156,.062],{uv:.85,oy:i*.23});
      m.box('cedar',[s*.467,y,0],[.064,.155,.49],{uv:.74,oy:i*.18});
    }
    for (const y of [.113,.561]) {
      m.box('iron',[0,y,s*.29],[1.012,.068,.07],{uv:.47});
      m.box('iron',[s*.485,y,0],[.05,.068,.575],{uv:.47});
      m.box('gold',[0,y,s*.327],[1.024,.016,.009],{uv:.5});
      m.box('gold',[s*.512,y,0],[.01,.016,.64],{uv:.5});
    }
    for (const x of [-.425,.425]) {
      m.box('iron',[x,.334,s*.319],[.1,.523,.028],{uv:.48});
      for (const y of [.153,.333,.513]) m.cyl('gold',[x,y,s*.335],.018,.014,{axis:'z',n:8});
    }
    // Octagonal side plates and lock rosettes.
    m.cyl('iron',[s*.5,.346,0],.128,.031,{axis:'x',n:12});
    m.cyl('gold',[s*.52,.346,0],.082,.018,{axis:'x',n:8});
    m.cyl('iron',[0,.408,s*.314],.147,.044,{axis:'z',n:8});
    m.cyl('gold',[0,.408,s*.34],.11,.02,{axis:'z',n:8});
    m.cyl('iron',[0,.408,s*.354],.054,.015,{axis:'z',n:8});
    m.cyl('gold',[0,.408,s*.364],.026,.014,{axis:'z',n:6});
    for (const x of [-.245,.245]) m.cyl('gold',[x,.36,s*.308],.04,.015,{axis:'z',n:4});
  }
}
function chestLid(m) {
  // Each strip is a half barrel. Close the inner surface and both ends
  // so the open lid has a lining and the straps turn over the crown.
  const steps=16;
  const point=(x,a,r)=>[x,.06+r*Math.sin(a),.31+r*Math.cos(a)];
  function band(mat, x, w, inner, outer) {
    const l=x-w/2, h=x+w/2;
    for(let i=0;i<steps;i++) {
      const a=Math.PI*i/steps, b=Math.PI*(i+1)/steps;
      for (const r of [inner,outer]) {
        const sign=r===outer ? 1 : -1;
        const normal=t=>[0,sign*Math.sin(t),sign*Math.cos(t)];
        const u=a*.45, v=b*.45;
        m.quad(mat,point(l,a,r),point(h,a,r),point(h,b,r),point(l,b,r),null,
          [l,u],[h,u],[h,v],[l,v],[normal(a),normal(a),normal(b),normal(b)]);
      }
      for (const p of [l,h]) m.quad(mat,point(p,a,inner),point(p,b,inner),point(p,b,outer),point(p,a,outer),
        [p===l?-1:1,0,0],[a,.1],[b,.1],[b,.15],[a,.15]);
    }
  }
  band('cedar',0,.998,.27,.307);
  for (const s of [-1,1]) {
    band('iron',s*.425,.096,.306,.326);
    band('gold',s*.425,.026,.325,.332);
    band('gold',s*.112,.019,.306,.312);
    m.box('iron',[0,.032,.31+s*.293],[1.026,.066,.071],{uv:.55});
    m.box('gold',[0,.045,.31+s*.329],[1.028,.017,.01],{uv:.52});
    m.box('iron',[s*.486,.032,.31],[.051,.066,.536],{uv:.55});
    for(let i=0;i<steps;i++) {
      const a=Math.PI*i/steps, b=Math.PI*(i+1)/steps;
      for(const d of [-1,1]) {
        const x=s*(.484+d*.015);
        m.tri('iron',[x,.06,.31],point(x,a,.302),point(x,b,.302),[s*d,0,0],
          [.5,.5],[.5+.45*Math.cos(a),.5+.45*Math.sin(a)],[.5+.45*Math.cos(b),.5+.45*Math.sin(b)]);
      }
    }
    m.cyl('gold',[s*.501,.171,.31],.073,.018,{axis:'x',n:8});
    m.cyl('iron',[s*.31,0,0],.038,.18,{axis:'x',n:10});
  }
}
// The shrine's only stone texture is packed into the glb. Split mineral
// seams run diagonally through the blue slate, with pale quartz in the cut.
const chestMaps = join(ROOT, '../../../out/chest-maps');
const shrineMaps = join(ROOT, '../../../out/shrine-maps');
function slate(u, v, o) {
  const grain = fbm(u,v,85,3,509), cloud = fbm(u,v,6,5,514);
  const fold = v + u + .28*fbm(u,v,4,6,511);
  const seam = 1-smooth(.001,.011,Math.abs(fold-Math.round(fold)));
  const crack = 1-smooth(.002,.036,Math.abs(fbm(u,fold,5,5,513)-.47));
  const value = .13+.26*cloud+.12*grain+.22*seam-.09*crack;
  o.r = value*1.19; o.g = value*1.07; o.b = value*.95;
  o.h = .24*cloud+.08*grain-.08*crack+.035*seam;
  o.ro = .43+.28*grain; o.ao = 1-.31*crack;
}

// Turn a bevelled section around the vertical axis for the steps or
// around Z for the arch. Each pair is radius and height (depth on the arch).
function course(m, mat, section, centre, n, angle = 2*Math.PI, upright = false) {
  const at = (r,h,c,s) => upright ? [r*c,centre+r*s,h] : [r*c,h,r*s];
  const uv = ([x,y,z]) => [x*.54+(upright?0:y), (upright?y:z)*.54+(upright?z:y)];
  for (let i=0; i<n; i++) {
    const a = angle*i/n, b = angle*(i+1)/n;
    const c = Math.cos((a+b)/2), s = Math.sin((a+b)/2);
    for (let j=1; j<section.length; j++) {
      const [r,h] = section[j-1], [q,k] = section[j];
      const dr = q-r, dh = k-h, l = Math.hypot(dr,dh);
      const normal = upright ? [dh*c/l,dh*s/l,-dr/l] : [dh*c/l,-dr/l,dh*s/l];
      const points = [[r,h,a],[r,h,b],[q,k,b],[q,k,a]].map(([radius,height,t]) =>
        at(radius,height,Math.cos(t),Math.sin(t)));
      m.quad(mat,...points,normal,...points.map(uv));
    }
  }
}

function shrine(m) {
  const rock = 'shrine_slate', gold = 'electrum';
  // Keep the step heights and the opening of the collision model.
  course(m,rock,[[1.58,-.06],[1.6,.08],[1.54,.15],[1.57,.205],[1.53,.24],
    [1.16,.24],[1.09,.30],[1.09,.39],[1.13,.435],[1.085,.48],[.1,.48]],0,40);
  m.cyl(gold,[0,.464,0],.105,.035,{n:16});
  for (const [r,y] of [[1.57,.104],[1.095,.365]]) {
    course(m,gold,[[r-.02,y-.018],[r+.017,y-.012],[r+.017,y+.012],[r-.02,y+.018]],0,40);
  }
  // The same inlaid sun that appears behind the throne.
  for (const [r,y] of [[1.39,.245],[.96,.485],[.34,.485]]) {
    course(m,gold,[[r+.016,y],[r-.016,y]],0,40);
  }
  for (let i=0; i<24; i++) {
    const a = i*Math.PI/12, r = i%3 ? .58 : .91;
    const tip = (x,z) => [x*Math.cos(a)-z*Math.sin(a),.487,x*Math.sin(a)+z*Math.cos(a)];
    m.tri(gold,tip(.36,-.042),tip(r,0),tip(.36,.042),[0,1,0],[0,0],[1,.5],[0,1]);
  }
  for (const side of [-1,1]) {
    const x = side*.85;
    m.cyl(rock,[x,1.265,0],.189,1.23,{n:10,r1:.16,uv:1.3});
    for (const [h,r,depth] of [[.56,.26,.18],[.708,.21,.11],[1.84,.22,.15]]) {
      m.cyl(rock,[x,h,0],r,depth,{n:8,r1:r*.92,uv:1.2});
      m.cyl(gold,[x,h+depth*.5,0],r+.009,.038,{n:12,uv:.6});
    }
    for (let k=0; k<6; k++) {
      const a = k*Math.PI/3;
      m.cyl(gold,[x+.167*Math.sin(a),1.267,.167*Math.cos(a)],.019,1.03,{n:5,caps:false});
    }
    for (const z of [-.192,.192])
      m.box('shrine_glass',[x,1.27,z],[.037,.72,.018]);
    m.cyl(rock,[x,2.14,0],.14,.47,{n:8,r1:.055});
    m.cyl(gold,[x,2.475,0],.085,.25,{n:8,r1:.006});
  }
  const arch = (mat,profile) => course(m,mat,profile,1.85,36,Math.PI,true);
  arch(rock,[[.68,-.165],[.72,-.203],[.96,-.203],[1.02,-.13],[1.02,.13],
    [.96,.203],[.72,.203],[.68,.165],[.68,-.165]]);
  for (const r of [.714,.942])
    arch(gold,[[r+.025,-.21],[r-.019,-.22],[r-.028,-.16],[r-.028,.16],
      [r-.019,.22],[r+.025,.21],[r+.025,-.21]].reverse());
  // A comb of gilt rays rises above the carved vault.
  for (let i=1; i<24; i++) {
    const a = i*Math.PI/24, c = Math.cos(a), s = Math.sin(a);
    const r = i===12 ? 1.57 : i%4===0 ? 1.42 : i%2===0 ? 1.28 : 1.16;
    const at = (d,w,z) => [d*c-w*s,1.85+d*s+w*c,z];
    for (const side of [-1,1]) {
      const z = side*.214;
      m.quad(i%2 ? gold : 'shrine_glass',at(.748,0,z),at(.82,.033,z),at(.905,0,z),at(.82,-.033,z),
        [0,0,side],[0,.5],[.5,1],[1,.5],[.5,0]);
      for (const f of [-1,1]) {
        m.tri(gold,at(1.006,.042*f,0),at(1.006,0,.095*side),at(r,0,0),
          [-s*f*.82,c*f*.82,.57*side],[0,0],[0,1],[1,.5]);
      }
    }
  }
  m.cyl(gold,[0,2.65,0],.24,.47,{axis:'z',n:20});
  m.cyl(rock,[0,2.65,0],.20,.493,{axis:'z',n:20});
}
function crystal(m) {
  // Flat facets retain the split between the dark edges and the bright core.
  for (let i=0; i<8; i++) {
    const a=i*Math.PI/4, b=a+Math.PI/4;
    for (const s of [-1,1]) {
      const point = t => [.31*Math.cos(t),0,.31*Math.sin(t)];
      m.tri('shrine_glass',point(a),point(b),[0,.61*s,0],
        [.89*Math.cos((a+b)/2),.45*s,.89*Math.sin((a+b)/2)],[0,0],[1,0],[.5,1]);
    }
  }
}
function tree(m) { // a broad leafy tree: a leaning trunk, three limbs, foliage in lumpy clusters
  lathe(m, 'bark', [[-0.3, 0.42], [0.2, 0.34], [1.8, 0.26], [3.4, 0.2]], { n: 10, uv: 1 });
  const limbs = [[1.2, 3.4, 0.4], [-1.0, 3.6, -0.6], [0.2, 4.1, 1.0]];
  for (const [x, y, z] of limbs) m.cyl('bark', [x * 0.5, (y + 3.0) / 2, z * 0.5], 0.14, y - 2.6, { r1: 0.08, n: 7, uv: 1 });
  const clusters = [[0, 5.0, 0, 2.0], [1.4, 4.4, 0.5, 1.5], [-1.3, 4.6, -0.6, 1.5], [0.3, 4.4, 1.4, 1.4], [-0.4, 5.6, -0.2, 1.3], [0.6, 4.0, -1.3, 1.2]];
  clusters.forEach(([x, y, z, r], i) => blob(m, 'leaf', [x, y, z], r, { nu: 9, nv: 6, rough: 0.25, seed: 20 + i, sy: 0.8 }));
}
function treeGold(m) { // the canyon's autumn tree: the same build in amber
  lathe(m, 'bark', [[-0.3, 0.36], [0.2, 0.3], [2.4, 0.2]], { n: 9, uv: 1 });
  [[0, 3.6, 0, 1.6], [1.0, 3.1, 0.4, 1.2], [-0.9, 3.3, -0.4, 1.2], [0.2, 4.2, 0.2, 1.0]].forEach(([x, y, z, r], i) => blob(m, 'leaf_gold', [x, y, z], r, { nu: 9, nv: 6, rough: 0.25, seed: 40 + i, sy: 0.8 }));
}
function mangrove(m) { // the marsh: a tree up on stilt roots, a teal crown
  for (let i = 0; i < 5; i++) { const a = (i / 5) * Math.PI * 2; m.cyl('bark', [Math.cos(a) * 0.5, 0.45, Math.sin(a) * 0.5], 0.08, 1.3, { r1: 0.12, n: 6, uv: 1 }); }
  lathe(m, 'bark', [[0.8, 0.3], [3.2, 0.2]], { n: 8, uv: 1 });
  [[0, 4.0, 0, 1.8], [1.2, 3.5, 0.3, 1.3], [-1.1, 3.7, -0.3, 1.3]].forEach(([x, y, z, r], i) => blob(m, 'leaf_teal', [x, y, z], r, { nu: 9, nv: 6, rough: 0.3, seed: 60 + i, sy: 0.7 }));
}
function pine(m) { // the keep's hill: a dark pine, stacked cones
  lathe(m, 'bark', [[-0.3, 0.26], [1.5, 0.18]], { n: 8, uv: 1 });
  for (let i = 0; i < 4; i++) m.cyl('pine', [0, 1.6 + i * 1.05, 0], 1.7 - i * 0.35, 1.5, { r1: 0.15, n: 10, uv: 1 });
}
function rock(m) { blob(m, 'rock', [0, 0.35, 0], 1.0, { nu: 9, nv: 6, rough: 0.28, seed: 7, sy: 0.65, flat: 0.5 }); }
function rockTall(m) { blob(m, 'rock', [0, 1.1, 0], 0.9, { nu: 8, nv: 6, rough: 0.25, seed: 8, sy: 1.6, flat: 0.75 }); }
function lever(m) { // a stone post with an iron lever (the handle is the game's to turn)
  m.box('stone', [0, 0.5, 0], [0.5, 1.0, 0.5], { uv: 1 });
  m.box('iron', [0, 1.0, 0], [0.12, 0.08, 0.3], { uv: 0.3 });
}
function leverArm(m) { m.cyl('iron', [0, 0.35, 0], 0.035, 0.7, { n: 8, uv: 0.3 }); blob(m, 'cloth_red', [0, 0.72, 0], 0.08, { nu: 8, nv: 5, rough: 0, seed: 9 }); }
function banner(m) { // a crimson banner on a pole (the keep)
  m.cyl('iron', [0, 2.0, 0], 0.05, 4.0, { n: 8, uv: 0.5 });
  m.cyl('iron', [0, 3.9, 0.35], 0.03, 0.8, { axis: 'z', n: 6, uv: 0.5 });
  m.box('cloth_red', [0, 3.0, 0.38], [0.04, 1.7, 0.66], { uv: 1 });
  m.box('gold', [0, 3.0, 0.38], [0.05, 0.3, 0.3], { uv: 0.3 });
}
function cart(m) { // a hand cart, tipped onto its shafts
  m.box('wood', [0, 0.75, 0], [1.3, 0.12, 2.0], { uv: 0.8 });
  for (const sx of [-1, 1]) { m.box('wood', [sx * 0.62, 1.0, 0], [0.08, 0.45, 2.0], { uv: 0.8 }); m.cyl('wood', [sx * 0.75, 0.48, 0.2], 0.48, 0.08, { axis: 'x', n: 14, uv: 0.6 }); m.cyl('iron', [sx * 0.75, 0.48, 0.2], 0.5, 0.05, { axis: 'x', n: 14, uv: 0.6, caps: false }); }
  for (const sx of [-1, 1]) m.box('wood', [sx * 0.4, 0.36, -1.6], [0.07, 0.07, 1.6], { uv: 0.6 });
  m.box('wood', [0, 0.1, -2.35], [0.9, 0.07, 0.07], { uv: 0.6 });
}
function lanternPost(m) { // an iron post with a hanging lantern (the game lights it)
  m.cyl('iron', [0, 1.2, 0], 0.05, 2.4, { n: 8, uv: 0.5 });
  m.box('iron', [0, 2.38, 0.25], [0.06, 0.06, 0.55], { uv: 0.5 });
  m.box('iron', [0, 2.0, 0.48], [0.22, 0.04, 0.22], { uv: 0.4 }); m.box('iron', [0, 1.72, 0.48], [0.24, 0.04, 0.24], { uv: 0.4 });
  m.box('glow_amber', [0, 1.86, 0.48], [0.16, 0.24, 0.16], { uv: 0.3 });
}
function grassTuft(m) { // reeds for the marsh edge
  for (let i = 0; i < 9; i++) { const a = i * 2.4, r = 0.15 + 0.08 * (i % 3); m.cyl('leaf_teal', [Math.cos(a) * r, 0.55, Math.sin(a) * r], 0.02, 1.1, { r1: 0.004, n: 4, uv: 1 }); }
}

if (want('textures')) {
  for (const [n, f] of Object.entries(SETS)) { const [t, s] = f(); writeSet(TEX, n, t, s); console.log('set', n); }
}
if (want('props') || want('shrine')) {
  writeSet(shrineMaps, 'slate_vein', bake(512, slate), 2.4);
  writeProp('shrine', shrine);
  writeProp('crystal', crystal);
}
if (want('props') || want('chest')) {
  writeSet(chestMaps, 'cedar', bake(256, planks({color: [.41,.195,.089], n: 4, seed: 519, wet: .24})), 1.35);
  writeProp('chest', chest);
  writeProp('chest_lid', chestLid);
}
if (want('props')) {
  for (const [n, f] of [['sword', sword], ['maul', maul], ['spear', spear], ['bigaxe', bigaxe], ['heart', heart], ['charm', charm], ['tonic', tonic],
    ['tree', tree], ['tree_gold', treeGold], ['mangrove', mangrove], ['pine', pine],
    ['lever', lever], ['lever_arm', leverArm], ['banner', banner], ['lantern_post', lanternPost]]) writeProp(n, f);
  { const m0 = new Mesher(); }
  writeProp('key_sun', (m) => key(m, 'gold')());
  writeProp('key_moon', (m) => key(m, 'glow_violet')());
}

// ── flora: trees with leaf-card crowns, one glb per species with two nodes, Trunk and Crown (the game instances them
// per region and sways the crown in the wind about the top of the trunk) ──
function leafTexture(path, N = 512, seed = 5) {
  const px = new Uint8Array(N * N * 4);
  const leaves = [];
  for (let i = 0; i < 90; i++) {
    const a = hash2(i, 1, seed) * Math.PI * 2, r = Math.sqrt(hash2(i, 2, seed)) * 0.42;
    leaves.push({ x: 0.5 + Math.cos(a) * r, y: 0.5 + Math.sin(a) * r, rot: hash2(i, 3, seed) * Math.PI, len: 0.07 + 0.04 * hash2(i, 4, seed), k: 0.62 + 0.38 * hash2(i, 5, seed) });
  }
  for (let y = 0; y < N; y++) for (let x = 0; x < N; x++) {
    const u = x / N, v = y / N;
    let best = null, bd = 1;
    for (const l of leaves) {
      const dx = u - l.x, dy = v - l.y, c = Math.cos(l.rot), s = Math.sin(l.rot);
      const lx = (dx * c + dy * s) / l.len, ly = (-dx * s + dy * c) / (l.len * 0.45);
      const d = lx * lx + ly * ly;
      if (d < 1 && d < bd) bd = d, best = { l, lx, ly };
    }
    const o = (y * N + x) * 4;
    if (!best) { px[o] = 90; px[o + 1] = 120; px[o + 2] = 60; px[o + 3] = 0; continue; }
    const vein = Math.abs(best.ly) < 0.08 ? 0.82 : 1, edge = 1 - 0.25 * bd;
    const k = best.l.k * vein * edge;
    px[o] = Math.round(200 * k); px[o + 1] = Math.round(230 * k); px[o + 2] = Math.round(170 * k); px[o + 3] = 255;
  }
  save(path, N, N, 4, px);
}
const LEAF_PNG = join(TEX, 'leaves_c.png');
/** a cluster of crossed leaf cards: three quads through c, normals pointing out from the crown's middle (soft light) */
function cards(m, mat, c, r, mid, seed, droop = 0) {
  const rot = hash2(seed, 7, 3) * Math.PI;
  const axes = [[Math.cos(rot), 0, Math.sin(rot)], [-Math.sin(rot), 0, Math.cos(rot)]];
  const nrm = (p) => { const d = [p[0] - mid[0], (p[1] - mid[1]) * 0.6 + 0.4, p[2] - mid[2]], l = Math.hypot(...d) || 1; return d.map((x) => x / l); };
  const quad = (A, B, C, D) => m.quad(mat, A, B, C, D, null, [0, 1], [1, 1], [1, 0], [0, 0], [nrm(A), nrm(B), nrm(C), nrm(D)]);
  for (const ax of axes) { // two upright cards
    const h = r * (1 + droop);
    quad([c[0] - ax[0] * r, c[1] - h, c[2] - ax[2] * r], [c[0] + ax[0] * r, c[1] - h, c[2] + ax[2] * r], [c[0] + ax[0] * r, c[1] + r * 0.9, c[2] + ax[2] * r], [c[0] - ax[0] * r, c[1] + r * 0.9, c[2] - ax[2] * r]);
  }
  const a = axes[0], b = axes[1]; // and one lying flat
  quad([c[0] - a[0] * r - b[0] * r, c[1], c[2] - a[2] * r - b[2] * r], [c[0] + a[0] * r - b[0] * r, c[1], c[2] + a[2] * r - b[2] * r], [c[0] + a[0] * r + b[0] * r, c[1], c[2] + a[2] * r + b[2] * r], [c[0] - a[0] * r + b[0] * r, c[1], c[2] - a[2] * r + b[2] * r]);
}
/** clusters spread over an ellipsoid crown */
function crownOf(m, mat, mid, rad, n, r, seed, droop = 0) {
  cards(m, mat, mid, r * 1.2, mid, seed, droop);
  for (let i = 0; i < n; i++) {
    const u = hash2(i, 1, seed) * 2 - 1, a = hash2(i, 2, seed) * Math.PI * 2, k = 0.55 + 0.45 * hash2(i, 3, seed), s = Math.sqrt(1 - u * u);
    cards(m, mat, [mid[0] + Math.cos(a) * s * rad[0] * k, mid[1] + u * rad[1] * k, mid[2] + Math.sin(a) * s * rad[2] * k], r * (0.8 + 0.4 * hash2(i, 4, seed)), mid, seed * 31 + i, droop);
  }
}
const SPECIES = {
  oak: { bark: [0.55, 0.42, 0.34], leaf: [0.34, 0.6, 0.16], trunk: (m) => { lathe(m, 'bark', [[-0.3, 0.42], [0.3, 0.32], [2.4, 0.24], [3.6, 0.18]], { n: 10, uv: 1 }); for (const [x, z] of [[1, 0.3], [-0.8, -0.6], [0.1, 0.9]]) m.cyl('bark', [x * 0.5, 3.6, z * 0.5], 0.12, 1.4, { r1: 0.06, n: 6, uv: 1 }); }, crown: { mid: [0, 4.9, 0], rad: [2.5, 1.7, 2.5], n: 9, r: 1.4 } },
  birch: { bark: [0.92, 0.9, 0.84], leaf: [0.6, 0.76, 0.22], trunk: (m) => lathe(m, 'bark', [[-0.3, 0.22], [0.3, 0.18], [4.5, 0.1]], { n: 8, uv: 1 }), crown: { mid: [0, 5.2, 0], rad: [1.5, 2.2, 1.5], n: 12, r: 0.9 } },
  aspen: { bark: [0.85, 0.8, 0.7], leaf: [0.98, 0.66, 0.14], trunk: (m) => lathe(m, 'bark', [[-0.3, 0.24], [0.3, 0.2], [3.4, 0.12]], { n: 8, uv: 1 }), crown: { mid: [0, 4.0, 0], rad: [1.7, 1.6, 1.7], n: 12, r: 0.95 } },
  willow: { bark: [0.45, 0.36, 0.3], leaf: [0.24, 0.6, 0.48], trunk: (m) => { for (let i = 0; i < 5; i++) { const a = (i / 5) * Math.PI * 2; m.cyl('bark', [Math.cos(a) * 0.45, 0.45, Math.sin(a) * 0.45], 0.08, 1.3, { r1: 0.12, n: 6, uv: 1 }); } lathe(m, 'bark', [[0.8, 0.3], [3.4, 0.2]], { n: 8, uv: 1 }); }, crown: { mid: [0, 4.0, 0], rad: [2.4, 1.2, 2.4], n: 11, r: 1.25, droop: 0.9 } },
  pine: { bark: [0.42, 0.3, 0.24], leaf: [0.14, 0.38, 0.2], trunk: (m) => lathe(m, 'bark', [[-0.3, 0.26], [6.0, 0.08]], { n: 8, uv: 1 }), crown: { tiers: [[1.6, 2.0], [2.6, 1.7], [3.6, 1.35], [4.6, 1.0], [5.5, 0.65], [6.2, 0.35]], r: 0.8 } },
  fir: { bark: [0.4, 0.3, 0.26], leaf: [0.62, 0.74, 0.74], trunk: (m) => lathe(m, 'bark', [[-0.3, 0.24], [5.4, 0.08]], { n: 8, uv: 1 }), crown: { tiers: [[1.4, 1.8], [2.4, 1.5], [3.4, 1.2], [4.4, 0.85], [5.2, 0.5], [5.8, 0.3]], r: 0.75 } },
  windswept: { bark: [0.5, 0.42, 0.36], leaf: [0.4, 0.64, 0.2], trunk: (m) => { lathe(m, 'bark', [[-0.3, 0.3], [1.5, 0.22]], { n: 8, uv: 1 }); m.cyl('bark', [0.6, 2.4, 0], 0.18, 2.0, { r1: 0.1, n: 6, uv: 1 }); }, crown: { mid: [1.6, 3.6, 0], rad: [2.6, 1.0, 1.6], n: 12, r: 1.0 } },
  deepwood: { bark: [0.36, 0.3, 0.3], leaf: [0.12, 0.5, 0.42], trunk: (m) => lathe(m, 'bark', [[-0.3, 0.5], [0.4, 0.4], [6.5, 0.22]], { n: 10, uv: 1 }), crown: { mid: [0, 8.0, 0], rad: [3.2, 2.4, 3.2], n: 9, r: 1.85 } },
};
function writeSpecies(name, sp) {
  const glb = new Glb();
  const bark = glb.pbr('bark_' + name, TEX, 'wood', { tint: sp.bark, rough: 0.95 });
  const leaf = glb.pbr('leaf_' + name, TEX, null, { tint: sp.leaf, rough: 0.82, metal: 0, alphaMode: 'MASK', alphaCutoff: 0.45, doubleSided: true });
  glb.materials[leaf].pbrMetallicRoughness.baseColorTexture = { index: glb.tex(LEAF_PNG) };
  const t = new Mesher(), c = new Mesher();
  sp.trunk(t);
  const cr = sp.crown;
  if (cr.tiers) cr.tiers.forEach(([y, rr], i) => { for (let k = 0; k < 6; k++) { const a = k / 6 * Math.PI * 2 + i; cards(c, 'leaf', [Math.cos(a) * rr * 0.6, y, Math.sin(a) * rr * 0.6], cr.r * (rr / 1.6 + 0.4), [0, y - 0.6, 0], i * 13 + k, 0.2); } });
  else crownOf(c, 'leaf', cr.mid, cr.rad, cr.n, cr.r, name.length * 7 + 3, cr.droop ?? 0);
  glb.sceneNodes.push(glb.node({ name: 'Trunk', mesh: glb.mesh(name + '_trunk', t.prims({ bark })) }));
  glb.sceneNodes.push(glb.node({ name: 'Crown', mesh: glb.mesh(name + '_crown', c.prims({ leaf })) }));
  // the impostor crown for far tiles: the same silhouette from a few large clusters (a tenth of the cards)
  const fc = new Mesher();
  if (cr.tiers) [0, 2, 4].forEach((ti) => { const [y, rr] = cr.tiers[ti]; cards(fc, 'leaf', [0, y + 0.3, 0], cr.r * (rr / 1.6 + 0.4) * 1.9, [0, y - 0.6, 0], ti * 13, 0.2); });
  else crownOf(fc, 'leaf', cr.mid, cr.rad, 2, cr.r * 1.9, name.length * 7 + 3, cr.droop ?? 0);
  glb.sceneNodes.push(glb.node({ name: 'CrownFar', mesh: glb.mesh(name + '_crown_far', fc.prims({ leaf })) }));
  glb.write(join(MOD, 'flora_' + name + '.glb'));
  console.log('flora', name);
}
// (every species but the glowcap is the Stylized Nature kit's trees now: tools/make-stylized.mjs)
const STYLIZED_SPECIES = ['oak', 'birch', 'aspen', 'willow', 'pine', 'fir', 'windswept', 'deepwood'];
if (want('flora')) {
  leafTexture(LEAF_PNG);
  for (const [n, sp] of Object.entries(SPECIES)) if (!STYLIZED_SPECIES.includes(n)) writeSpecies(n, sp);
  // (tools/make-glowcap.mjs generates the glowcap separately)
}

// ── the sky's clouds: a tileable sheet of painted cumulus (alpha the cloud), drawn on a dome round the camera: each
// cloud a cluster of round puffs (bigger in the middle) with a crisp edge, lit white on its sun side and a cool lavender
// away from it and in its thick middle (from the softened cover: thinner toward the sun is lit), painted volumes; a few
// thin streaks of high cloud between them ──
if (want('clouds')) {
  const N = 1024, A = new Float32Array(N * N), L = new Float32Array(N * N);
  const sun = [0.6, -0.8];
  for (let k = 0; k < 34; k++) {
    const cx = hash2(k, 1, 501) * N, cy = hash2(k, 2, 501) * N, n = 5 + Math.floor(hash2(k, 3, 501) * 8), ang = (hash2(k, 4, 501) - 0.5) * 0.8, size = 18 + 30 * hash2(k, 5, 501);
    for (let i = 0; i < n; i++) {
      const t = (i / (n - 1)) * 2 - 1, r = size * (1 - 0.55 * t * t) * (0.75 + 0.5 * hash2(k, 10 + i, 502));
      const ox = cx + Math.cos(ang) * t * size * n * 0.32 + (hash2(k, 30 + i, 503) - 0.5) * size * 0.6, oy = cy + Math.sin(ang) * t * size * n * 0.32 + (hash2(k, 50 + i, 503) - 0.5) * size * 0.6;
      for (let y = Math.floor(oy - r - 2); y <= oy + r + 2; y++) for (let x = Math.floor(ox - r - 2); x <= ox + r + 2; x++) {
        const dx = x - ox, dy = y - oy, d = Math.hypot(dx, dy);
        const cov = smooth(r + 1.2, r - 1.2, d);
        if (cov <= 0) continue;
        const i2 = (((y % N) + N) % N) * N + (((x % N) + N) % N);
        A[i2] = Math.max(A[i2], cov);
      }
    }
  }
  // the cover softened (three wrapping box passes of radius 22), then lit where it thins toward the sun
  const B = Float32Array.from(A), T = new Float32Array(N * N), R = 22;
  for (let pass = 0; pass < 3; pass++) {
    for (let y = 0; y < N; y++) { let t = 0; for (let k = -R; k <= R; k++) t += B[y * N + ((k + N) % N)]; for (let x = 0; x < N; x++) { T[y * N + x] = t / (2 * R + 1); t += B[y * N + ((x + R + 1) % N)] - B[y * N + ((x - R + N) % N)]; } }
    for (let x = 0; x < N; x++) { let t = 0; for (let k = -R; k <= R; k++) t += T[((k + N) % N) * N + x]; for (let y = 0; y < N; y++) { B[y * N + x] = t / (2 * R + 1); t += T[((y + R + 1) % N) * N + x] - T[((y - R + N) % N) * N + x]; } }
  }
  for (let y = 0; y < N; y++) for (let x = 0; x < N; x++) {
    const sx = (x + Math.round(sun[0] * 26) + N) % N, sy = (y + Math.round(sun[1] * 26) + N) % N;
    L[y * N + x] = 0.55 + (B[y * N + x] - B[sy * N + sx]) * 3.5 - (B[y * N + x] - 0.5) * 0.5;
  }
  const px = new Uint8Array(N * N * 4);
  for (let y = 0; y < N; y++) for (let x = 0; x < N; x++) {
    const i = y * N + x, u = x / N, v = y / N;
    const streak = smooth(0.6, 0.72, fbm(u, v, 2, 5, 93)) * smooth(0.45, 0.6, fbm(u * 1, v, 6, 2, 94)) * 0.3;
    const billow = fbm(u,v,21,5,182)-.5;
    const k = smooth(.1,1.08,L[i]+billow*.94);
    const c = [.54+.46*k,.59+.35*k,.7+.16*k];
    const body = smooth(.28,.79,.11*A[i]+.89*B[i]+.7*billow);
    const a = Math.max(body, streak*.74), o = i * 4;
    px[o] = Math.round(255 * c[0]); px[o + 1] = Math.round(255 * c[1]); px[o + 2] = Math.round(255 * c[2]); px[o + 3] = Math.round(255 * a);
  }
  save(join(TEX, 'clouds_c.png'), N, N, 4, px);
  console.log('clouds');
}

// Soft radial occlusion profile for the actors' contact decals.
if (want('contact')) {
  const n = 96, px = new Uint8Array(n*n*4).fill(255);
  for (let y=0; y<n; y++) for (let x=0; x<n; x++) {
    const d = Math.hypot(2*(x+.5)/n-1,2*(y+.5)/n-1);
    px[(y*n+x)*4+3] = Math.round(255*Math.exp(-5*d*d)*(1-smooth(.75,1,d)));
  }
  save(join(TEX,'fx','contact.png'),n,n,4,px);
}

// A softer toe for skin in shade, a long shoulder for the bright sky.
// Compress chroma towards both endpoints and split the cool and warm
// tones by luminance. Bake the whole transform into the existing LUT.
if (want('luts')) {
  mkdirSync(join(ROOT, 'grade'), { recursive: true });
  const N = 33, a = 11.65, mid = .434;
  const sig = x => 1/(1+Math.exp(-a*(x-mid)));
  const toe = sig(0), span = sig(1)-toe;
  const film = x => .008+.976*(.135*x+.865*(sig(x)-toe)/span);
  const lines = ['TITLE "emberthrone dusk"', `LUT_3D_SIZE ${N}`];
  for (let b = 0; b < N; b++) for (let g = 0; g < N; g++) for (let r = 0; r < N; r++) {
    const rgb = [r,g,b].map(c=>film(c/(N-1)));
    const l = .2126*rgb[0]+.7152*rgb[1]+.0722*rgb[2];
    const sat = .74-.13*smooth(.64,.99,l);
    const cool = (1-smooth(.09,.52,l))*smooth(0,.09,l);
    const warm = smooth(.38,.84,l);
    const split = [-.016*cool+.022*warm, .004*cool+.004*warm, .037*cool-.031*warm];
    const c = rgb.map((x,k)=>Math.max(0,Math.min(1,l+(x-l)*sat+split[k]+.112*l*(1-l)*Math.tanh(6*(l-.42)))));
    lines.push(c.map(x=>x.toFixed(5)).join(' '));
  }
  writeFileSync(join(ROOT, 'grade', 'contrast.cube'), lines.join('\n') + '\n');
  console.log('lut');
}
