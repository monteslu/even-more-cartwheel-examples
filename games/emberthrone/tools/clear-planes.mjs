// After the scan and tree generators, separate folded scan faces and
// coincident leaf cards in model space. All crown levels use the same
// vertices. Move each card as a unit and keep its UVs and indices.
// Verify in world space with node tests/coplanar.mjs emberthrone.
import { readFileSync, writeFileSync } from 'node:fs'
import { hash2 } from './chars/texlib.mjs'

const sub = (a,b) => a.map((x,i)=>x-b[i])
const dot = (a,b) => a[0]*b[0]+a[1]*b[1]+a[2]*b[2]
const cross = ([x,y,z],[u,v,w]) => [y*w-z*v,z*u-x*w,x*v-y*u]
const unit = n => { const l=Math.hypot(...n); return n.map(x=>x/(l||1)) }
const axes = [0,1,2]

// A little extra clearance covers the smaller instances in the world.
function overlap(a,b,gap) {
  if (Math.abs(dot(a.n,b.n)) < .9988) return false
  for (let j=0;j<3;j++) {
    if (Math.abs(dot(a.n,sub(b.p[j],a.p[0]))) > gap ||
        Math.abs(dot(b.n,sub(a.p[j],b.p[0]))) > gap) return false
  }
  for (const t of [a,b]) for (let j=0;j<3;j++) {
    const axis=unit(cross(a.n,sub(t.p[j],t.p[(j+1)%3])))
    const u=a.p.map(v=>dot(axis,v)), v=b.p.map(w=>dot(axis,w))
    if (Math.min(Math.max(...u),Math.max(...v))-Math.max(Math.min(...u),Math.min(...v)) < .00001) return false
  }
  return true
}

function clear(name) {
  const file = new URL('../assets/models/'+name+'.glb',import.meta.url)
  const buf=readFileSync(file), len=buf.readUInt32LE(12)
  const g=JSON.parse(buf.subarray(20,20+len)), tree=name.startsWith('flora_')
  function array(id) {
    const a=g.accessors[id], view=g.bufferViews[a.bufferView]
    const Type={5126:Float32Array,5123:Uint16Array,5125:Uint32Array}[a.componentType]
    if (!Type || view.byteStride) throw Error('Expected packed positions and indices')
    return new Type(buf.buffer,buf.byteOffset+28+len+(view.byteOffset||0)+(a.byteOffset||0),a.count*(a.type==='VEC3'?3:1))
  }
  const gap = tree ? .002 : .003
  const target=g.meshes.find(m=>!tree||m.name==='Crown').primitives[0].attributes.POSITION
  const pos=array(target)
  let edits=0
  // The upright cards follow the plane of the hanging twigs. Give each
  // leaf a small independent pitch around its centre, including in wind.
  if (tree && !g.extras?.leafPitch) {
    for (let v=0;v<pos.length;v+=12) {
      const p=[0,3,6,9].map(i=>Array.from(pos.subarray(v+i,v+i+3)))
      const n=unit(cross(sub(p[1],p[0]),sub(p[2],p[0])))
      const pitch=.09+.14*hash2(v,0,81)
      for (let j=0;j<4;j++) for (const k of axes)
        pos[v+3*j+k]+=(p[j][1]-(p[0][1]+p[2][1])*.5)*pitch*n[k]
    }
    g.extras={...g.extras,leafPitch:true}
    edits++
  }
  for (let pass=0;pass<16;pass++) {
    const faces=[]
    for (const m of g.meshes) {
      if (tree && !['Crown','Trunk','TrunkFar'].includes(m.name)) continue
      const prim=m.primitives[0], xyz=array(prim.attributes.POSITION), ix=array(prim.indices)
      for(let i=0;i<ix.length;i+=3) {
        const ids=Array.from(ix.subarray(i,i+3))
        const p=ids.map(k=>Array.from(xyz.subarray(3*k,3*k+3)))
        const n=unit(cross(sub(p[1],p[0]),sub(p[2],p[0])))
        const lo=axes.map(k=>Math.min(...p.map(v=>v[k])))
        const hi=axes.map(k=>Math.max(...p.map(v=>v[k])))
        faces.push({ids,p,n,lo,hi,editable:prim.attributes.POSITION===target})
      }
    }
    faces.sort((a,b)=>a.lo[1]-b.lo[1])
    const moved=new Set()
    for(let i=0;i<faces.length;i++) {
      const a=faces[i]
      for(let j=i+1;j<faces.length && faces[j].lo[1]<=a.hi[1]+gap;j++) {
        const b=faces[j]
        if (!a.editable && !b.editable) continue
        if (b.lo[0]>a.hi[0]+gap || a.lo[0]>b.hi[0]+gap || b.lo[2]>a.hi[2]+gap || a.lo[2]>b.hi[2]+gap) continue
        if (!overlap(a,b,gap)) continue
        const t=b.editable?b:a, other=b.editable?a:b
        if (tree) {
          const start=Math.floor(t.ids[0]/4)*4
          if (moved.has(start)) continue
          if (!t.ids.every(v=>v>=start && v<start+4)) throw Error('Expected four corners per card')
          const sign=hash2(start,pass,17)<.5?-1:1
          for (let j=0;j<4;j++) for (const k of axes) pos[3*(start+j)+k]+=sign*.007*t.n[k]
          moved.add(start)
        } else {
          const v=t.ids.find(id=>!other.ids.includes(id))
          if (v===undefined || moved.has(v)) continue
          const d=dot(t.n,sub(t.p[t.ids.indexOf(v)],other.p[0]))<0?-.005:.005
          for (const k of axes) pos[3*v+k]+=d*t.n[k]
          moved.add(v)
        }
      }
    }
    if (!moved.size) break
    edits+=moved.size
    if (pass===15) throw Error('Unresolved folds in '+name)
  }
  if (!edits) return
  const a=g.accessors[target]
  for (const k of axes) {
    const values=pos.filter((_,i)=>i%3===k)
    a.min[k]=Math.min(...values)
    a.max[k]=Math.max(...values)
  }
  const json=Buffer.from(JSON.stringify(g))
  const header=Buffer.from(buf.subarray(0,20)), n=(json.length+3)&~3
  header.writeUInt32LE(n,12)
  header.writeUInt32LE(buf.length+n-len,8)
  writeFileSync(file,Buffer.concat([header,json,Buffer.alloc(n-json.length,32),buf.subarray(20+len)]))
  console.log(name,edits,'adjustments')
}
for (const name of ['rock_moss_a','rock_moss_b','bush','flora_oak','flora_birch','flora_pine','flora_fir','flora_aspen','flora_willow','flora_windswept','flora_deepwood']) clear(name)
