// Original lantern fungi for Glowcap Wood. Run node games/emberthrone/tools/make-glowcap.mjs.
// The full and simplified surfaces share a UV atlas and overlap at the
// 3.4 m hinge, so the animated cap can sway without exposing a gap.
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { Glb } from './chars/gltf-writer.mjs';
import { cells, clamp, fbm, hash2, lerp, save, smooth } from './chars/texlib.mjs';

const here = dirname(fileURLToPath(import.meta.url));
const gen = join(here, '../../../out/glowcap');
const tau = Math.PI*2, { sin, cos } = Math;
const blend = (a,b,t) => a.map((n,i) => lerp(n,b[i],t));

// Angle runs along U. V follows the stem or travels from the underside
// of the cap over the lip to its centre. Leave the top skin dark so that
// the lamellae and the pores remain readable against backlit foliage.
function surfaceMaps(cap) {
  const width = 512, height = cap ? 384 : 256;
  const color = new Uint8Array(width*height*3), glow = new Uint8Array(color.length);
  for (let y = 0; y < height; y++) for (let x = 0; x < width; x++) {
    const u = x/width, v = y/height, offset = 3*(y*width+x);
    const cloud = fbm(u,v,8,5,45), fleck = hash2(x,y,58);
    const warp = u + (cap ? .027 : .047)*(fbm(u,v,5,4,15)-.5);
    const grain = fbm(warp,v*.18,56,3,77);
    const streak = cap ? .5+.5*cos(tau*(warp*76+v*.3)) : .5;

    let rgb;
    if (!cap) {
      // A wet, mossy foot breaks into patches of exposed fibrous flesh.
      // Split fibres along the grain, then let the folds gather at the skirt.
      const root = smooth(.07,.72,v+.2*(cloud-.5));
      const [d,edge,id] = cells(warp,v*.62,38,368);
      const pulp = fbm(warp,v*.38,35,4,97);
      const fibre = smooth(.38,.72,grain*.62+pulp*.38);
      rgb = blend([91,52,51],[204,149,98],root);
      rgb = blend(rgb,[98,37,36],smooth(.46,.82,grain)*.66);
      const groove = (1-smooth(.015,.12,edge-d))*smooth(.49,.68,pulp);
      const collar = 1-.54*Math.exp(-((v-.59+.08*(cloud-.5))**2)/.0032);
      const hem = smooth(.61,.65,v)*(1-smooth(.65,.73,v));
      rgb = blend(rgb,[176,83,43],hem*(.42+.50*fibre));
      rgb = blend(rgb,[197,130,70],smooth(.8,1,v)*.68);
      rgb = rgb.map(c => c*collar*(.64+.36*fibre-.26*groove+.19*(fleck-.5)));
      const moss = 1-smooth(.13,.21,v-.39*(cloud-.5)-.12*(pulp-.5));
      const tuft = smooth(.26,.72,cloud*.42+pulp*.35+fleck*.23);
      rgb = blend(rgb,blend([28,26,28],[72,75,42],tuft),moss);
      const scale = (1-smooth(.12,.31,d))*smooth(.64,.79,id);
      rgb = blend(rgb,[223,173,112],scale*(.12+.29*pulp)*(1-moss));
    } else {
      const skin = smooth(.385,.43,v+.028*(cloud-.5));
      // Primary ribs run all the way to the stipe. A shorter second
      // set of folds fans out as the gap widens near the rim.
      const angle = tau*(u*24+.14*(cloud-.5)+.11*v);
      const primary = (.5+.5*cos(angle))**3;
      const fork = smooth(.12,.31,v+.1*(cloud-.5))*(.5-.5*cos(angle))**5;
      const vein = .066+.934*(primary+.67*fork);
      const occlusion = .12+.88*smooth(.085,.29,v);
      const rim = Math.exp(-((v-.39)**2)/.0012);
      const [dist,,seed] = cells(u,v*.8,31,56);
      const spots = (1-smooth(.04,.2,dist)) * smooth(.6,.91,seed)*smooth(.45,.55,v)*(1-smooth(.86,.98,v));
      const mottling = smooth(.27,.8,.68*cloud+.32*grain);
      const top = blend([69,17,41],[200,70,29],mottling);
      const underside = [35+112*vein,12+58*vein,7+18*vein].map(c=>c*occlusion);
      rgb = blend(underside,top,skin);
      const light = Math.min(1,rim*.57+spots);
      rgb = blend(rgb,[255,214,117],light);
      const e = clamp((1-skin)*vein*occlusion + light);
      glow.set([255*e,126*e,34*e],offset);
    }
    const shade = .66+.35*grain+.17*cloud+.11*fleck+.06*streak;
    color.set(rgb.map(c=>clamp(c*shade,0,255)),offset);
  }
  const key = cap ? 'lantern' : 'stipe';
  save(join(gen,key+'.png'),width,height,3,color);
  if (cap) save(join(gen,'gills.png'),width,height,3,glow);
  return join(gen,key+'.png');
}

// Radius, height and V. A skirt flares below the crown and the ribs
// spread at the foot where the stem meets the moss.
const stem = [[.66,-.42,.01],[.62,.24,.1],[.4,.57,.2],[.28,1.2,.36],[.22,2,.5],
  [.24,2.47,.61],[.49,2.43,.65],[.4,2.62,.72],[.24,2.75,.8],[.31,3.18,.91],[.42,3.65,.99]];
const cap = [[.005,3.32,.01],[.39,3.28,.08],[.89,3.33,.17],[1.61,3.46,.29],
  [2.04,3.57,.366],[2.09,3.64,.39],[2.01,3.77,.432],[1.68,4.07,.54],
  [1.22,4.37,.68],[.73,4.61,.81],[.36,4.71,.91],[.005,4.74,.99]];

function position(profile,i,a) {
  let [r,y] = profile[i];
  const wave = .068*sin(a*3+.4)+.033*sin(a*7)+.017*sin(a*13);
  if (profile === cap) {
    y += r*(.106*cos(a)+wave);
    r *= 1+wave*.55;
  } else {
    r *= 1+(.11+.19*(1-smooth(.3,1.3,y)))*sin(a*6+.51*y);
    if (i === 6) y += wave-.065*(1+cos(9*a));
    if (i === 7) y += .53*wave;
  }
  return [cos(a)*r+.13*sin(1.85*y), y, sin(a)*r+.068*sin(2.6*y)];
}
function geometry(profile,segments,rows) {
  const g = { pos:[], nrm:[], uv:[], idx:[] };
  const sub = (a,b) => a.map((x,i)=>x-b[i]);
  for (const i of rows) for (let j = 0; j <= segments; j++) {
    const a = tau*j/segments;
    const [x,y,z] = sub(position(profile,Math.min(i+1,profile.length-1),a),position(profile,Math.max(i-1,0),a));
    const [u,v,w] = sub(position(profile,i,a+.001),position(profile,i,a-.001));
    const n = [y*w-z*v,z*u-x*w,x*v-y*u], length = Math.hypot(...n);
    const p = position(profile,i,a);
    // Fold the close underside along the primary gills. Keep the
    // broad cap normals so the lit edge stays soft in motion.
    if (profile === cap && segments === 72 && i>0 && i<5)
      p[1] -= (j%3===0 ? 1 : .12)*[0,.024,.105,.136,.035][i];
    g.pos.push(...p);
    g.nrm.push(...n.map(k=>k/length));
    g.uv.push(j/segments,profile[i][2]);
    if (i && j) {
      const d = g.pos.length/3-1, b = d-segments-1;
      g.idx.push(b-1,d-1,b, b,d-1,d);
    }
  }
  return g;
}

const glb = new Glb();
function material(name,isCap) {
  const id = glb.pbr(name,null,null,{rough:isCap ? .56 : .84, doubleSided:true});
  const m = glb.materials[id];
  m.pbrMetallicRoughness.baseColorTexture = {index:glb.tex(surfaceMaps(isCap))};
  if (isCap) {
    m.emissiveFactor = [.76,.64,.48];
    m.emissiveTexture = {index:glb.tex(join(gen,'gills.png'))};
  }
  return id;
}
const stipe = material('Stipe',false), mantle = material('Lantern',true);
function part(name,profile,segments,rows=profile.map((_,i)=>i)) {
  const g = geometry(profile,segments,rows);
  if (!g.nrm.every(Number.isFinite)) throw Error(name+' has degenerate normals');
  const mesh = glb.mesh(name,g,profile === cap ? mantle : stipe);
  glb.sceneNodes.push(glb.node({name,mesh}));
  console.log(name,g.idx.length/3,'triangles');
}
part('Trunk',stem,24);
part('TrunkFar',stem,10,[0,2,4,5,6,7,8,10]);
part('Crown',cap,72);
part('CrownMid',cap,18,[0,1,3,5,7,9,11]);
part('CrownFar',cap,10,[0,5,8,11]);
glb.write(join(here,'../assets/models/flora_glowcap.glb'));
