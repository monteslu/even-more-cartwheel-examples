// A travelling collar with a longer fall over the unarmoured shoulder.
// Use the open strip of the vest atlas and the existing cloth draw.
import { bake } from './make-textures.mjs';
import { fbm, smooth } from './texlib.mjs';

const X = 256, Y = 912, W = 1152, H = 320, PAD = 16;
export function wayfarerWrap(d) {
  for (const g of d.groups) if (g.set === 'wayfarer_gear') {
    for (let i = 0; i < g.uv.length; i += 2) {
      const x = g.uv[i]*2048, y = g.uv[i+1]*2048;
      if (x >= X-PAD && x <= X+W+PAD && y >= Y-PAD && y <= Y+H+PAD)
        throw Error('No room for the wrap on the vest atlas');
    }
  }
  const cloth = d.groups.find(g => g.key === 'outfit');
  // Half-width, back depth, front depth, shoulder height, central drop, V.
  const rows = [
    [.218,.078,.15,1.287,.084,0], [.241,.094,.174,1.284,.085,.045],
    [.245,.097,.18,1.299,.079,.135], [.235,.088,.169,1.321,.074,.235],
    [.227,.094,.171,1.338,.067,.31], [.209,.086,.142,1.363,.051,.44],
    [.166,.075,.126,1.383,.042,.54], [.141,.082,.121,1.392,.034,.62],
    [.126,.073,.105,1.405,.028,.72], [.113,.079,.104,1.417,.022,.79],
    [.101,.079,.102,1.436,.024,.91], [.076,.056,.083,1.433,.02,.96],
    [.042,.025,.05,1.398,.018,1]
  ];
  const count = 64;
  function point(i,j) {
    const [w,back,front,y,drop,v] = rows[j];
    const a = 2*Math.PI*i/count, s = Math.sin(a), c = Math.cos(a);
    const fall = (1-v)**1.6, arm = smooth(.33,.95,Math.abs(s));
    const fold = (.008*Math.cos(8*a-3*v)+.005*Math.sin(5*a+4*v))*(1-.6*v);
    const width = w + fold - (s>0 ? .101 : .008)*arm*fall*s;
    const cap = smooth(.045,.146,-s*w)*(1-smooth(.176,.26,-s*w));
    // Clear the shoulder blade as the arm swings forward.
    const blade = smooth(.12,.64,-c)*smooth(.015,.081,-s*w)*(1-smooth(.54,.8,v));
    const depth = (c<0 ? back : front) + fold + .018*arm*fall + .014*cap + .033*blade;
    return [s*width, y-drop*Math.abs(c)**3+.046*s*fall+.025*cap*smooth(.05,.36,v)+.009*Math.cos(3*a+6*v),
      Math.sign(c)*Math.abs(c)**.62*depth+.008*v];
  }
  const add = {pos:[],nrm:[],uv:[],joints:[],weights:[],idx:[]};
  const offset = cloth.pos.length/3, diff = (a,b) => a.map((x,k)=>x-b[k]);
  for (let j=0; j<rows.length; j++) for (let i=0; i<=count; i++) {
    const p = point(i,j);
    add.pos.push(...p);
    const [x,y,z] = diff(point(i+1,j),point(i-1,j));
    const [a,b,c] = diff(point(i,Math.min(rows.length-1,j+1)),point(i,Math.max(0,j-1)));
    const n = [y*c-z*b,z*a-x*c,x*b-y*a], length = Math.hypot(...n);
    add.nrm.push(...n.map(k=>k/length));
    add.uv.push((X+W*i/count)/2048,(Y+H*rows[j][5])/2048);
    const side = p[0]>0 ? 'L' : 'R', arm = smooth(.085,.27,Math.abs(p[0]));
    const sleeve = arm*smooth(.1,.29,Math.abs(p[0]))*.76;
    const neck = .25*smooth(1.365,1.435,p[1])*(1-arm);
    add.joints.push(...['Chest','Shoulder'+side,'UpperArm'+side,'Neck'].map(k=>d.bones.indexOf(k)));
    add.weights.push(1-arm-neck,arm-sleeve,sleeve,neck);
    if (i<count && j<rows.length-1) {
      const k = offset+j*(count+1)+i, l = k+count+1;
      add.idx.push(k,k+1,l,l,k+1,l+1);
    }
  }
  if (add.joints.some(i => i<0)) throw Error('Missing wrap joint on the Wayfarer rig');
  for (const [key,values] of Object.entries(add))
    cloth[key] = cloth[key].constructor.from([...cloth[key],...values]);
  d.tris += add.idx.length/3;

  // A double border with small gold sunbursts woven into the lower hem.
  const t = bake(W,(u,v,o)=>{
    const x = Math.abs(24*u-Math.round(24*u)), y = Math.abs(v-.153)*4;
    const line = (d,w) => 1-smooth(w,w+.008,Math.abs(d));
    const gold = Math.max(line(v-.058,.013),line(v-.246,.006),line(v-.863,.009),
      line(x+y-.31,.036),line(x+y,.105),line(v-.41-.015*Math.cos(48*Math.PI*u),.004));
    const fleck = fbm(u,v,77,3,46);
    const weave = .69+.41*fleck+.18*fbm(u,v,11,3,123)+.09*Math.sin(6.283*(228*u+73*v));
    const base = v<.26 ? [.14,.078,.094] : [.08,.243,.268];
    const shadow = 1-.41*line(v-.52,.038)-.31*line(v-.73,.017);
    [o.r,o.g,o.b] = base.map((k,i)=>(k+([.694,.487,.235][i]-k)*gold)*weave*shadow);
    o.ro = .94-.16*gold;
    o.h = .18*gold+.11*fleck;
    o.ao = shadow;
  },H);
  const normal = t.normals(1.2);
  return (bytes,ch,suffix) => {
    for (let j=-PAD;j<H+PAD;j++) for (let i=-PAD;i<W+PAD;i++) {
      const p = ((Y+j)*2048+X+i)*ch;
      const k = Math.min(H-1,Math.max(j,0))*W+(i+W)%W;
      for (let c=0;c<3;c++) {
        const f = suffix==='c' ? t.a[c][k] : suffix==='n' ? normal[3*k+c]/255 :
          c===0 ? t.ao[k] : c===1 ? t.rough[k] : 0;
        bytes[p+c] = Math.round(255*Math.min(1,Math.max(f,0)));
      }
      if (ch===4) bytes[p+3] = 255;
    }
  };
}
