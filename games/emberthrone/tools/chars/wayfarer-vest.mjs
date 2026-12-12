// The vest is unwrapped in a single strip with its seam at the front.
// Emboss the rising bird and the stitched hem directly into the existing
// atlas. The UVs stretch around the waist, so draw in approximate metres.
import { join } from 'node:path';
import { wayfarerWrap } from './wayfarer-wrap.mjs';
import { readPngAny } from '../../../../tests/emberthrone-ground.mjs';
import { save, smooth } from './texlib.mjs';

function tooling(x, y) {
  const h = y - .156;
  const band = (d,r) => 1-smooth(r-.001,r+.001,Math.abs(d));
  const diamond = Math.abs(h)*.46+x;
  const arch = .097 + .35*x;
  const step = x/.045;
  const scallop = Math.abs(step-Math.round(step))*.038;
  const edge = Math.min(y,.436-y);
  const stitch = band(edge-.009,.0015) * (Math.cos(step*25)>.1);
  const braid = band(.035-edge-scallop,.0025);
  const seam = band(edge-.042,.002) + band(edge-.015,.0015);
  // Swept wings, a hollow sun and the three long tail feathers.
  let gold = Math.max(stitch,braid,seam,band(diamond-.031,.0035),band(diamond,.012));
  for (let j=0;j<4;j++) {
    const t = (x-.022-j*.003)/(.14-j*.025);
    if (t<0 || t>1) continue;
    const line = h+.008-.024*j + t*(.075-.008*j) + .015*Math.sin(t*Math.PI);
    gold = Math.max(gold,band(line,.0085*(1-t)+.001));
  }
  if(h>.027 && h<.142) {
    const t = (h-.027)/.115;
    gold = Math.max(gold,band(x-(.041-.029*t),.009*(1-t)),band(x,.009*(1-t)));
  }
  if(x<.17) gold = Math.max(gold,band(Math.hypot(x,h+.087)-.018,.003),band(h+.087,.002)*band(x,.008));
  const panel = smooth(arch-.002,arch+.002,y)*(1-smooth(.29,.30,y));
  return { gold: Math.min(1,gold), panel };
}

export function wayfarerVest(d,dir) {
  const wrap = wayfarerWrap(d);
  const set = 'wayfarer_stitched';
  for (const g of d.groups) if(g.set==='wayfarer_gear') g.set=set;
  for (const suffix of ['c','orm','n']) {
    const {w,h,ch,px} = readPngAny(join(dir,'wayfarer_gear_'+suffix+'.png'));
    if(w!==2048 || h!==2048 || ch<3) throw Error('Unexpected vest atlas');
    const bytes = Uint8Array.from(px);
    for (let j=1732;j<=2006;j++) for (let i=6;i<=528;i++) {
      const x=Math.abs(i-267)*.00076, y=(j-1732)*.0016;
      const {gold,panel}=tooling(x,y);
      const p=(j*w+i)*ch;
      if(suffix==='c') {
        const light = .57+.34*px[p]/160+.11*Math.sin(2.1*(i+j));
        for(let k=0;k<3;k++) {
          const base = px[p+k]*(.94-panel*[.22,.08,.02][k]);
          bytes[p+k]=Math.min(255,Math.round(base*(1-gold)+gold*[211,163,97][k]*light));
        }
      } else if(suffix==='orm') {
        bytes[p+1]=Math.round(px[p+1]*(1-gold)+143*gold);
        bytes[p+2]=Math.round(55*gold);
      } else {
        const relief = (a,b) => tooling(a,b).gold;
        const u = (px[p]-128)/128 + Math.sign(i-267)*.4*(relief(x-.00076,y)-relief(x+.00076,y));
        const v = (px[p+1]-128)/128 + .4*(relief(x,y+.0016)-relief(x,y-.0016));
        const scale = 127/Math.hypot(u,v,1);
        bytes[p]=128+u*scale; bytes[p+1]=128+v*scale; bytes[p+2]=128+scale;
      }
    }
    wrap(bytes,ch,suffix);
    save(join(dir,set+'_'+suffix+'.png'),w,h,ch,bytes);
  }
}
