// The raiders' folded riding shawl uses the vacant corner of the outfit
// atlas. Keep the existing cloth primitive, skin, and regional dye.
import { join } from 'node:path';
import { readPngAny } from '../../../../tests/emberthrone-ground.mjs';
import { bake } from './make-textures.mjs';
import { fbm, save, smooth } from './texlib.mjs';

const W = 480, H = 272, X = 528, Y = 736, PAD = 8;
function weave(dir) {
  const t = bake(W, (u,v,o) => {
    const fleck = fbm(u,v,67,3,703);
    const fibre = .65+.36*fleck+.25*fbm(u,v,10,4,843)+.095*Math.sin(6.28*(125*u+63*v));
    const stripe = (h,w) => 1-smooth(w,w+.005,Math.abs(v-h));
    const x = Math.abs(20*u-Math.round(20*u));
    const diamond = x+Math.abs(v-.16)*5;
    const gold = Math.max(stripe(.061,.009),stripe(.264,.008),stripe(.29,.003),
      stripe(.61,.011),stripe(.827,.006),1-smooth(.026,.07,Math.abs(diamond-.39)),
      1-smooth(.07,.145,diamond));
    const red = v>.285 && v<.624;
    const ground = red ? [.405,.185,.105] : [.123,.242,.252];
    const thread = [.635,.431,.194];
    const occlusion = .76+.24*smooth(.01,.18,Math.abs(v-.64));
    [o.r,o.g,o.b] = ground.map((c,k) => (c+(thread[k]-c)*gold)*fibre*occlusion);
    o.h = .12*fleck+.14*gold;
    o.ro = .92-.17*gold;
    o.ao = occlusion;
  }, H);
  const normals = t.normals(1.4);
  for (const suffix of ['c','n','orm']) {
    const { w,h,ch,px } = readPngAny(join(dir,'raider_gear_'+suffix+'.png'));
    if (w!==1024 || h!==1024 || ch<3) throw Error('Unexpected raider atlas');
    const bytes = Uint8Array.from(px);
    for (let y=-PAD; y<H+PAD; y++) for (let x=-PAD; x<W+PAD; x++) {
      const i = Math.min(H-1,Math.max(y,0))*W+(x+W)%W;
      const start = ((Y+y)*w+X+x)*ch;
      for (let k=0; k<3; k++) {
        const val = suffix==='c' ? t.a[k][i] : suffix==='n' ? normals[3*i+k]/255 :
          k===0 ? t.ao[i] : k===1 ? t.rough[i] : 0;
        bytes[start+k] = Math.round(255*Math.min(1,Math.max(val,0)));
      }
      if (ch===4) bytes[start+3]=255;
    }
    save(join(dir,'raider_woven_'+suffix+'.png'),w,h,ch,bytes);
  }
}

export function raiderShawl(d,dir) {
  const g = d.groups.find(g=>g.key==='outfit');
  for (const group of d.groups.filter(g=>g.set==='raider_gear')) {
    for (let i=0;i<group.uv.length;i+=2) {
      if (group.uv[i]*1024>=X-PAD && group.uv[i+1]*1024>=Y-PAD)
        throw Error('No room for the shawl in the new atlas');
    }
    group.set='raider_woven';
  }
  weave(dir);
  const count=52, offset=g.pos.length/3;
  const added={pos:[],nrm:[],joints:[],weights:[],uv:[],idx:[]};
  // Shoulder width, depth, height, drop at centre, distance along cloth.
  const rows=[
    [.272,.169,1.258,.127,0],[.305,.194,1.25,.127,.04],
    [.307,.20,1.276,.116,.12],[.3,.201,1.31,.106,.235],
    [.294,.202,1.329,.099,.285],[.291,.202,1.361,.088,.37],
    [.274,.196,1.39,.075,.46],[.247,.185,1.428,.059,.56],
    [.208,.17,1.46,.055,.625],[.197,.186,1.47,.059,.665],
    [.18,.163,1.492,.046,.745],[.176,.179,1.515,.056,.819],
    [.147,.156,1.541,.056,.895],[.128,.123,1.527,.056,.96],
    [.065,.075,1.47,.03,1]
  ];
  const at=(i,j)=>{
    const [w,r,h,drop,v]=rows[j], a=i*2*Math.PI/count;
    const s=Math.sin(a), c=Math.cos(a);
    const fold=(.014*Math.sin(9*a+v*4)+.011*Math.sin(5*a-v*5))*(1-.55*v);
    // Rise over the sleeve cap before rolling back in to the neck.
    const cap=smooth(.38,.83,Math.abs(s))*(1-smooth(.53,.77,v));
    return [(w+fold+.029*cap)*s,h+.025*cap-.019*smooth(.35,.86,-c)*(1-v)-drop*Math.abs(c)**3+(.035*s+.014*Math.sin(3*a+v))*(1-v),
      .012+(r+fold+.023*cap)*Math.sign(c)*Math.abs(c)**.64
        -.039*smooth(.0,.81,-c)*(1-smooth(.62,.88,v))];
  };
  const sub=(a,b)=>a.map((x,i)=>x-b[i]);
  for (let j=0;j<rows.length;j++) for (let i=0;i<=count;i++) {
    const p=at(i,j);
    added.pos.push(...p);
    const [x,y,z]=sub(at(i+1,j),at(i-1,j));
    const [a,b,c]=sub(at(i,Math.min(rows.length-1,j+1)),at(i,Math.max(0,j-1)));
    const n=[y*c-z*b,z*a-x*c,x*b-y*a];
    const length=Math.hypot(...n);
    added.nrm.push(...n.map(k=>k/length));
    added.uv.push((X+W*i/count)/1024,(Y+H*rows[j][4])/1024);
    // Reduce the twist transferred from the sleeve into the back panel.
    const back=smooth(-.08,.17,-p[2]);
    const arm=smooth(.08,.335,Math.abs(p[0])), side=p[0]>0?'L':'R';
    const sleeve=arm*(.59-.08*back);
    added.joints.push(...['Chest','Shoulder'+side,'UpperArm'+side].map(name=>d.bones.indexOf(name)),0);
    added.weights.push(1-arm,arm-sleeve,sleeve,0);
    if (i<count && j<rows.length-1) {
      const k=offset+j*(count+1)+i, l=k+count+1;
      added.idx.push(k,k+1,l,l,k+1,l+1);
    }
  }
  for (const [key,values] of Object.entries(added))
    g[key]=g[key].constructor.from([...g[key],...values]);
  d.tris+=added.idx.length/3;
}
