// narrowline: frames of the Erosion port (his own canyon, canyon.bin, in the auto cart) at the walk times of the
// reference frames (his ?t=), on GL and WebGPU, through romdev, ranges only: per GPU one load, the course command and
// a range for the canyon to be made, then for each time one command, one step of a few hundred frames (the exposure
// settles over a second or two, as his does in the eight seconds his capture waits) and one screenshot.
//   node tests/narrowline-port.mjs <out dir> [--gpu gl|webgpu|gl,webgpu] [--at 0,45,95,150] [--course canyon.bin,...]
// Several courses: each its frames, named by the course (the packing's side by sides: the float canyon against the
// packed one, and the packed one again as the control). Prints the frame's missing program states and GPU errors and
// fails on either.
import { mkdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { openCart, gpusArg } from './lib/romdev.mjs';

const args = process.argv.slice(2);
const out = resolve(args.find((a) => !a.startsWith('--') && !/^(gl|webgpu|gl,webgpu|webgpu,gl|[0-9,]+|[a-z0-9.,-]+\.bin)$/.test(a)) || 'out/narrowline/port');
const opt = (k, d) => { const i = args.indexOf(k); return i >= 0 ? args[i + 1] : d; };
const ats = opt('--at', '0,45,95,150').split(',').map(Number);
const courses = opt('--course', 'canyon.bin').split(',');
mkdirSync(out, { recursive: true });
let fail = 0;
for (const gpu of gpusArg(args)) {
  const h = await openCart('narrowline_auto', { gpu, seed: null, tag: `port-${gpu}` });
  try {
    await h.step(120);
    for (const [ci, course] of courses.entries()) {
      await h.command(`course ${course}`);
      await h.step(180);
      for (const t of ats) {
        await h.command(`walk ${t} 1`);
        await h.step(300);
        const st = await h.state();
        const miss = st['cw.three.missing_states'], gerr = st['cw.gpu.errors'];
        console.log(`${gpu} ${course} t=${t}: cam ${st['cam.pos']} ball ${st['ball.pos']} tris ${st['view.triangles']}`);
        if (miss && String(miss).trim()) { console.log(`${gpu}: MISSING STATES ${miss}`); fail = 1; }
        if (gerr) { console.log(`${gpu}: GPU ERRORS ${gerr}`); fail = 1; }
        const tag = courses.length > 1 ? `-${ci}-${course.replace(/\.bin$/, '')}` : '';
        await h.shot(join(out, `port-${gpu}${tag}-t${t}.png`));
      }
    }
  } catch (e) {
    console.log(`${gpu}: FAILED ${e.message}`);
    fail = 1;
  } finally {
    await h.close();
  }
}
process.exit(fail);
