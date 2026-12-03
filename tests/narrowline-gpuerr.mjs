// narrowline: the first WebGPU errors of the cart (romdev keeps the cart's last 200 log lines; catalog status returns 40 of
// them), read after the load and after a few short ranges, so the first error is in the window.
//   node tests/narrowline-gpuerr.mjs [--gpu webgpu] [--app narrowline_auto]
import { openCart, call, gpusArg } from './lib/romdev.mjs';

const args = process.argv.slice(2);
const app = args.includes('--app') ? args[args.indexOf('--app') + 1] : 'narrowline_auto';
let fail = 0;
for (const gpu of gpusArg(args.includes('--gpu') ? args : ['', '--gpu', 'webgpu'])) {
  const h = await openCart(app, { gpu, seed: null, tag: `gpuerr-${gpu}` });
  const seen = new Set();
  const dump = async (when) => {
    const st = await call('catalog', { op: 'status' }, h.session);
    const log = (st.recentCartLog || st.cartLog || (st.host && st.host.recentCartLog) || []);
    const errs = (await h.state())['cw.gpu.errors'];
    console.log(`--- ${gpu} ${when}: cw.gpu.errors ${errs}, ${log.length} log line(s)`);
    for (const l of log) if (!seen.has(l)) { seen.add(l); console.log(l.slice(0, 1500)); }
    return errs;
  };
  try {
    await dump('after load');
    for (const n of (process.env.FINE ? [1, 2, 4, 8, ...Array(24).fill(1)] : [1, 2, 4, 8, 16, 32, 64, 128])) {
      await h.step(n);
      const e = await dump(`frame ${h.frame}`);
      if (e > 0) { fail = 1; break; }
    }
  } catch (e) { console.log(`${gpu}: FAILED ${e.message}`); fail = 1; }
  finally { await h.close(); }
}
process.exit(fail);
