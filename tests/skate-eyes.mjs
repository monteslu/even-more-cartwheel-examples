// Cast through the centre of each pupil in the exported rest pose. The
// front cap must cover the iris with triangles facing the camera.
import assert from 'node:assert/strict';
import { join } from 'node:path';
import { CAST, loadFigure } from './char-builds.mjs';

for (const name of Object.keys(CAST.skate.figures)) {
  const {joint,tris}=loadFigure(join(process.argv[2] ?? CAST.skate.dir,name+'.glb'));
  for (const side of ['L','R']) {
    const [x,y,z]=joint['LidU'+side];
    let front=-Infinity;
    const cross=(a,b)=>(a[0]-x)*(b[1]-y)-(a[1]-y)*(b[0]-x);
    for (const {v:[a,b,c],mat} of tris) {
      if (mat!=='eye_eye') continue;
      const u=cross(b,c), v=cross(c,a), w=cross(a,b), area=u+v+w;
      if (area<1e-12 || Math.min(u,v,w)<-area*1e-5) continue;
      front=Math.max(front,(u*a[2]+v*b[2]+w*c[2])/area-z);
    }
    assert.ok(front>.01,name+' '+side+' pupil open or reversed');
    console.log(name,side,'centre depth',(front*1000).toFixed(2),'mm');
  }
}
