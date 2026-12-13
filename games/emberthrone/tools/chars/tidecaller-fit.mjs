// Run after addRobeFront on the Tidecaller's freshly exported model. The
// waist is fixed to Hips. Below it, carry each pleat on its own spring.
export function fitTidecaller(source) {
  const buf = Buffer.from(source);
  const size = buf.readUInt32LE(12);
  const gltf = JSON.parse(buf.subarray(20, 20 + size).toString('utf8'));
  const names = gltf.skins[0].joints.map(i => gltf.nodes[i].name);
  const body = gltf.meshes[gltf.nodes.find(n => n.name === 'Body').mesh];
  const part = name => body.primitives.find(p => gltf.materials[p.material].name === name).attributes;
  function data(index, lanes) {
    const a = gltf.accessors[index], view = gltf.bufferViews[a.bufferView];
    const T = { 5121: Uint8Array, 5123: Uint16Array, 5126: Float32Array }[a.componentType];
    if (!T || a.normalized || (view.byteStride && view.byteStride !== lanes * T.BYTES_PER_ELEMENT))
      throw Error('Expected tightly packed Tidecaller attributes');
    return new T(buf.buffer, buf.byteOffset + 28 + size + (view.byteOffset || 0) + (a.byteOffset || 0), lanes * a.count);
  }
  const smooth = (lo, hi, x) => {
    const t = Math.max(0, Math.min(1, (x - lo) / (hi - lo)));
    return t * t * (3 - 2 * t);
  };
  const robe = part('robe_robe'), P = data(robe.POSITION, 3);
  const J = data(robe.JOINTS_0, 4), W = data(robe.WEIGHTS_0, 4);
  const hips = names.indexOf('Hips'), left = names.indexOf('RobeFL0'), right = names.indexOf('RobeFR0');
  if (Math.min(hips, left, right) < 0) throw Error('Missing front robe chains');

  for (let i = 0; i < P.length / 3; i++) {
    const k = 3 * i, x = P[k], y = P[k+1], z = P[k+2];
    const angle = Math.abs(Math.atan2(x, z)) * 180 / Math.PI;
    const carry = smooth(95, 40, angle) * smooth(.997, .90, y);
    if (carry <= 0) continue;
    // Leave room over the outside of a raised thigh, tapering the
    // extra fabric to zero at the opening, waistband and lower skirt.
    const ease = .014 * smooth(.9978, .924, y) * smooth(.70, .924, y) *
                 smooth(22, 40, angle) * smooth(90, 56, angle);
    const scale = 1 + ease / Math.hypot(x, z);
    P[k] *= scale;
    P[k+2] *= scale;

    const weights = new Map();
    const add = (bone, w) => { if (w > 1e-6) weights.set(bone, (weights.get(bone) || 0) + w); };
    for (let j = 4*i; j < 4*i+4; j++) {
      const transfer = J[j] === hips ? W[j] * carry : 0;
      add(J[j], W[j] - transfer);
      add(x > 0 ? left : right, transfer);
    }
    const top = [...weights].sort((a,b) => b[1] - a[1]).slice(0, 4);
    const total = top.reduce((s,pair) => s + pair[1], 0);
    if (!(total > 0)) throw Error('Unweighted robe vertex');
    for (let j = 0; j < 4; j++) {
      const [bone, weight] = top[j] || [hips, 0];
      J[4*i+j] = bone;
      W[4*i+j] = weight / total;
    }
  }

  // The original belt was a thin tube suspended around the flared
  // skirt. Continue its inside wall in to the tunic, closing the gap
  // visible from above. The buckle and outside leather stay in place.
  const belt = part('leather_leather'), B = data(belt.POSITION, 3), N = data(belt.NORMAL, 3);
  let lining = 0;
  for (let i = 0; i < B.length; i += 3) {
    const x = B[i], y = B[i+1], z = B[i+2];
    if (Math.abs(N[i+1]) > .9 || y < .95 || x*N[i] + z*N[i+2] >= 0) continue;
    B[i] *= .25;
    B[i+2] *= .25;
    lining++;
  }
  if (!lining) throw Error('Missing belt lining');
  return buf;
}
