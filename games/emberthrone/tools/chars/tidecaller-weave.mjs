// Feather the oversized weave into fine cloth on the Tidecaller's skirt.
// The source bake reduced XYZ together. Reconstruct the normal along Z
// so that normalizing it on the GPU keeps the softer weave.
import { join } from 'node:path';
import { copyFileSync } from 'node:fs';
import { readPngAny } from '../../../../tests/emberthrone-ground.mjs';
import { save } from './texlib.mjs';

export function tidecallerWeave(d, dir, out = dir) {
  const set = 'tidecaller_weave', src = 'tidecaller_gear';
  const robe = d.groups.find(g => g.set === src && g.cls === 'robe');
  if (!robe) throw Error('Missing Tidecaller skirt');
  const U = robe.uv.filter((_, i) => !(i % 2)), V = robe.uv.filter((_, i) => i % 2);
  for (const suffix of ['c', 'n']) {
    const { w, h, ch, px } = readPngAny(join(dir, src+'_'+suffix+'.png'));
    const bytes = Uint8Array.from(px);
    // Include the four pixels of padding from real_tex.Atlas.
    const x0 = Math.round(Math.min(...U)*w)-4, x1 = Math.round(Math.max(...U)*w)+4;
    const y0 = Math.round(Math.min(...V)*h)-4, y1 = Math.round(Math.max(...V)*h)+4;
    if (x0 < 0 || x1 > w || y0 < 0 || y1 > h || ch < 3) throw Error('Unexpected skirt UVs');
    const base = [55, 24, 105];
    for (let y = y0; y < y1; y++) for (let x = x0; x < x1; x++) {
      const p = (y*w+x)*ch;
      if (suffix === 'n') {
        const u = (px[p]-127.5)*.085, v = (px[p+1]-127.5)*.085;
        bytes[p] = Math.round(127.5+u);
        bytes[p+1] = Math.round(127.5+v);
        bytes[p+2] = Math.round(127.5 + Math.sqrt(127.5**2 - u*u - v*v));
      } else {
        for (let k = 0; k < 3; k++)
          bytes[p+k] = Math.round(base[k] + .18*(px[p+k]-base[k]));
      }
    }
    save(join(out,set+'_'+suffix+'.png'),w,h,ch,bytes);
  }
  copyFileSync(join(dir,src+'_orm.png'),join(out,set+'_orm.png'));
  for (const g of d.groups) if (g.set === src) g.set = set;
}
